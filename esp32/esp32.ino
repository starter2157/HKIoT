/**
 * esp32.ino — WiFi bridge between the STM32 and NETPIE.
 *
 * Transport only. It verifies a frame, turns key=value into JSON, publishes,
 * and translates MQTT commands back into frames. It holds no application state
 * and makes no decisions — the STM32 owns all of that, which is why the relay
 * keeps behaving correctly when this board loses its connection.
 *
 * Protocol: ../docs/PROTOCOL.md
 */
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"
#include "frame.h"

/* UART to the STM32. Any free pins work; these are clear of the ESP32-S3
   DevKit's strapping and flash pins. Must match the wiring in README.md. */
static const int PIN_UART_RX = 18;   /* <- STM32 PA9  (its TX) */
static const int PIN_UART_TX = 17;   /* -> STM32 PA10 (its RX) */

static const uint32_t LINK_BAUD = 115200;

/*
 * Telemetry goes to a Message API topic, not the device shadow.
 *
 * NETPIE's free tier allows 500,000 shadow writes a month; at 1 Hz we would
 * spend that in under six days, and the failure is silent — the dashboard just
 * stops updating. Real-time messages allow 9,000,000, which 1 Hz fits inside
 * comfortably. Nothing here needs the shadow's persistence: a dashboard that
 * opens late waits at most one second for the next frame.
 */
static const char *TOPIC_PUBLISH   = "@msg/data";
static const char *TOPIC_SUBSCRIBE = "@msg/cmd";

static const uint32_t RECONNECT_MIN_MS = 1000;
static const uint32_t RECONNECT_MAX_MS = 30000;

/* Associating takes a few seconds. Retrying sooner restarts the attempt before
   it can finish, which never converges. */
static const uint32_t WIFI_RETRY_MS = 10000;

/* How often to report what the STM32 link delivered. A bridge that is working
   is otherwise silent, which looks exactly like a bridge receiving nothing. */
static const uint32_t LINK_REPORT_MS = 10000;

static WiFiClient   net;
static PubSubClient mqtt(net);

static char     line[FRAME_MAX + 2];
static size_t   lineLen = 0;
static uint32_t reconnectDelay = RECONNECT_MIN_MS;
static uint32_t nextAttempt = 0;
static uint32_t nextWifiAttempt = 0;
static bool     wifiUp = false;

/* Link counters since the last report. */
static uint32_t rxBytes = 0;
static uint32_t rxPublished = 0;
static uint32_t rxNotSent = 0;
static uint32_t rxDropped = 0;
static uint32_t nextLinkReport = LINK_REPORT_MS;

/* ---- helpers ----------------------------------------------------------- */

/**
 * Add one "key=value" to a JSON object, as a number where the value parses
 * cleanly as one and as a string otherwise. Keeping this generic means a new
 * protocol field reaches the dashboard without touching this file.
 */
static void addField(JsonObject obj, char *field)
{
  char *eq = strchr(field, '=');
  if (eq == nullptr) {
    return;
  }
  *eq = '\0';
  const char *key = field;
  const char *value = eq + 1;

  char  *end = nullptr;
  double asNumber = strtod(value, &end);

  if (end != value && *end == '\0') {
    obj[key] = asNumber;
  } else {
    obj[key] = value;
  }
}

/** Publish a verified frame's payload as flat JSON on the telemetry topic. */
static void publishPayload(char type, char *payload)
{
  JsonDocument doc;
  JsonObject   data = doc.to<JsonObject>();

  data["type"] = String(type);

  /* payload begins with its leading comma. */
  char *save = nullptr;
  for (char *f = strtok_r(payload, ",", &save); f != nullptr;
       f = strtok_r(nullptr, ",", &save)) {
    addField(data, f);
  }

  char out[256];
  size_t n = serializeJson(doc, out, sizeof(out));
  if (n > 0 && mqtt.connected() && mqtt.publish(TOPIC_PUBLISH, out)) {
    rxPublished++;
  } else {
    rxNotSent++;
  }
}

/** Turn an inbound JSON command into a 'C' frame on the UART. */
static void onMqttMessage(char *topic, byte *payload, unsigned int length)
{
  (void)topic;

  JsonDocument doc;
  if (deserializeJson(doc, payload, length) != DeserializationError::Ok) {
    Serial.println("command was not valid JSON - ignored");
    return;
  }

  JsonObject obj = doc.as<JsonObject>();
  if (obj.isNull()) {
    return;
  }

  /* Build ",key=value,key=value" from whatever the dashboard sent. Unknown
     keys are harmless: the STM32 ignores the ones it does not recognise. */
  char body[FRAME_MAX];
  body[0] = '\0';

  for (JsonPair kv : obj) {
    char piece[48];

    if (kv.value().is<const char *>()) {
      snprintf(piece, sizeof(piece), ",%s=%s", kv.key().c_str(),
               kv.value().as<const char *>());
    } else {
      /* Trim a trailing ".0" so integers travel as integers. */
      double  v = kv.value().as<double>();
      if (v == (double)(long)v) {
        snprintf(piece, sizeof(piece), ",%s=%ld", kv.key().c_str(), (long)v);
      } else {
        snprintf(piece, sizeof(piece), ",%s=%.1f", kv.key().c_str(), v);
      }
    }

    if (strlen(body) + strlen(piece) < sizeof(body)) {
      strcat(body, piece);
    }
  }

  char frame[FRAME_MAX + 2];
  int  n = frameBuild('C', body, frame, sizeof(frame));
  if (n > 0) {
    Serial1.write((const uint8_t *)frame, (size_t)n);
    Serial.printf("-> %s", frame);
  }
}

/* ---- connection -------------------------------------------------------- */

/**
 * One connection attempt every WIFI_RETRY_MS, never more.
 *
 * Calling WiFi.begin() from every loop() iteration restarts the association
 * before the supplicant can complete it — the stack reports "sta is connecting,
 * cannot set config" and the connection never succeeds. The attempt needs to be
 * left alone once started.
 */
static void ensureWifi()
{
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiUp) {
      wifiUp = true;
      Serial.printf("wifi connected, ip %s\n", WiFi.localIP().toString().c_str());
    }
    return;
  }

  if (wifiUp) {
    wifiUp = false;
    Serial.println("wifi lost");
  }

  if (millis() < nextWifiAttempt) {
    return;
  }

  Serial.printf("connecting to %s\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  nextWifiAttempt = millis() + WIFI_RETRY_MS;
}

/**
 * One non-blocking connection attempt, backing off on failure.
 *
 * Blocking here would stall the serial read, and the STM32 keeps sending
 * regardless — a blocking reconnect is how you lose a second of data every
 * time the access point hiccups.
 */
static void ensureMqtt()
{
  if (mqtt.connected() || WiFi.status() != WL_CONNECTED) {
    return;
  }
  if (millis() < nextAttempt) {
    return;
  }

  Serial.print("connecting to NETPIE... ");
  if (mqtt.connect(NETPIE_CLIENT_ID, NETPIE_TOKEN, NETPIE_SECRET)) {
    Serial.println("ok");
    mqtt.subscribe(TOPIC_SUBSCRIBE);
    reconnectDelay = RECONNECT_MIN_MS;
  } else {
    Serial.printf("failed (rc=%d), retrying in %lu ms\n", mqtt.state(),
                  (unsigned long)reconnectDelay);
    nextAttempt = millis() + reconnectDelay;
    reconnectDelay = min(reconnectDelay * 2, RECONNECT_MAX_MS);
  }
}

/* ---- serial ------------------------------------------------------------ */

static void pumpSerial()
{
  while (Serial1.available() > 0) {
    char c = (char)Serial1.read();
    rxBytes++;

    if (c == '\n' || c == '\r') {
      if (lineLen > 0) {
        line[lineLen] = '\0';
        lineLen = 0;

        char type;
        char payload[FRAME_MAX];
        if (frameVerify(line, &type, payload, sizeof(payload))) {
          publishPayload(type, payload);
        } else {
          rxDropped++;
          Serial.printf("dropped: %s\n", line);
        }
      }
    } else if (lineLen < FRAME_MAX) {
      line[lineLen++] = c;
    } else {
      lineLen = 0;   /* overlong: resynchronise on the next frame */
    }
  }
}

/**
 * Every LINK_REPORT_MS, say what arrived from the STM32.
 *
 * "0 bytes" means nothing reaches GPIO18: check the wire from the Nucleo's D8
 * (PA9), a shared GND, and that TX and RX are not swapped. Bytes but no frames
 * means a baud-rate mismatch or a noisy line.
 */
static void reportLink()
{
  if ((int32_t)(millis() - nextLinkReport) < 0) {
    return;
  }
  nextLinkReport = millis() + LINK_REPORT_MS;

  Serial.printf("link: %lu bytes, %lu published, %lu not sent, %lu bad frames%s\n",
                (unsigned long)rxBytes, (unsigned long)rxPublished,
                (unsigned long)rxNotSent, (unsigned long)rxDropped,
                rxBytes == 0 ? "  <- nothing from the STM32 (check D8 -> GPIO18, GND)" : "");
  rxBytes = rxPublished = rxNotSent = rxDropped = 0;
}

/* ---- arduino ----------------------------------------------------------- */

void setup()
{
  Serial.begin(115200);
  Serial1.begin(LINK_BAUD, SERIAL_8N1, PIN_UART_RX, PIN_UART_TX);

  Serial.println("\n--- STM32 <-> NETPIE bridge ---");

  mqtt.setServer(NETPIE_HOST, NETPIE_PORT);
  mqtt.setCallback(onMqttMessage);
  mqtt.setBufferSize(512);

  ensureWifi();
}

void loop()
{
  ensureWifi();
  ensureMqtt();
  mqtt.loop();
  pumpSerial();
  reportLink();
}
