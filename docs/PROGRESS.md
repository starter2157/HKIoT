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

**Blocked / at risk.** Nothing yet. DHT11 timing is the known risk ahead.

**Next week.** Each peripheral brought up alone and printing to the console —
relay, MPU6050 `WHO_AM_I`, DHT11 read. ESP32 publishing a hello-world to NETPIE.
