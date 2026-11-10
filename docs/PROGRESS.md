# Weekly progress log

A short paragraph is submitted on MCV each week. Draft it here first so the report
can draw on it later, and so there is a record of who did what.

**Owner:** _name_ — one person is responsible for submitting this every week.

---

## Template

### Week of YYYY-MM-DD

**Done this week.** _What actually works now, not what was attempted._

**Blocked / at risk.** _Name the problem and who is on it._

**Next week.** _Concrete, assignable items._

---

## Week of 2026-11-10

**Done this week.** Repository created and scaffolded. Serial protocol between the
STM32 and the ESP32 specified (`docs/PROTOCOL.md` v1.0) so both halves can be built
in parallel. Pin assignments fixed, reusing the Lab 5 CubeMX configuration.

STM32 firmware written: MPU6050 and DHT11 drivers, the alarm and relay state
machine, frame encode/decode, and the FreeRTOS task wiring. The protocol and
control layers are free of HAL dependencies and covered by 58 host-side unit
tests, so the frame format and the alarm rules are verified without a board.

**Blocked / at risk.** None of the firmware has run on hardware yet — it
compiles and tests clean on the host, but the two drivers can only be proven on
the bench. DHT11 timing and the relay's active level are the open questions.

**Next week.** Create the CubeMX project per `stm32/README.md` and bring up each
peripheral alone: relay clicking, MPU6050 `WHO_AM_I` = 0x68, a plausible DHT11
reading. ESP32 publishing a hello-world to NETPIE.
