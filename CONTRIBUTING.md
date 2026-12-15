# Contributing

**English** · [ภาษาไทย](#ภาษาไทย)

Thank you for helping! This firmware is used for teaching, so clear code and clear documentation matter as much as
features.

## Ways to help

1. **Board test reports** — the most valuable contribution right now. Several features are tested on a PC but not
   yet on real hardware ([status](docs/en/14-testing-and-status.md)). Open an issue with the *Board test report*
   template.
2. **Bug reports** — use the *Bug report* template and include the firmware version and the serial log from boot.
3. **Documentation** — fixes and translations; keep `docs/en` and `docs/th` in step.
4. **Code** — fixes and features. For anything larger than a small fix, open an issue first so we can agree on the
   approach.
5. **Teaching material** — lab sheets, slides and project write-ups that worked in your class
   ([Learning and teaching](docs/en/17-learning-and-teaching.md#177-sharing-back)).

New to GitHub or to embedded systems? A question in an issue is welcome; nobody expects a perfect first report.

## Development set-up

- ModusToolbox 3.6, the kit, and `bash tools/setup.sh` once ([Getting started](docs/en/01-getting-started.md)).
- Without a board you can still work on most of the CM33 services, the web page and the AI engine:
  `bash tests/host/run.sh`, `python3 tools/dashboard_mock_server.py`,
  `python3 tools/mqtt_board_sim.py`.

## Pull request checklist

- [ ] One topic per pull request; a clear title and description (what, why, how tested).
- [ ] `bash tests/host/run.sh` passes; new behaviour has a test in `tests/host/` where possible.
- [ ] `make build` has no new warnings (`-Wall -Wextra`); GCC 14 rejects implicit declarations.
- [ ] Follow the ground rules in the [developer guide](docs/en/13-developer-guide.md#132-ground-rules): one owner per
      bus, bump `APP_SHARED_VERSION` when shared structures change, no `%f`, UTF-8-safe truncation, flash writes only
      through `storage_*`/`settings_*`.
- [ ] Web page changes: edit `proj_cm33_ns/web/*`, run `python3 tools/embed_web.py`, commit both.
- [ ] Edge AI feature changes: C, JavaScript and Python together; `python3 tests/host/ai_parity.py` passes.
- [ ] User-visible changes: update `CHANGELOG.md` and the docs **in both languages** (a short Thai or English line is
      fine; maintainers can help translate).
- [ ] Say whether you tested on a real board, and how.

## Coding style

C11, 4-space indent, braces on every `if`, `snake_case`, `static` for file-local symbols, fixed-width integer types,
explicit `U` suffixes on unsigned constants, comments that explain *why*. Python: standard library first, PEP 8.
Keep third-party code unmodified where possible; put fixes to fetched libraries in `patches/`.

## Licensing of contributions

By submitting a contribution you agree that it is licensed under the Apache License 2.0, as stated in section 5 of
the licence. Do not submit code you do not have the right to license this way. Add a line to `docs/CREDITS.md` when
you bring in third-party material.

## Conduct

Be kind and constructive. Questions from students are welcome — there are no silly questions here.

---

## ภาษาไทย

ขอบคุณที่ช่วยกันครับ เฟิร์มแวร์นี้ใช้สอน โค้ดและเอกสารที่อ่านเข้าใจง่ายจึงสำคัญพอ ๆ กับฟีเจอร์

### ช่วยได้อย่างไร

1. **รายงานผลทดสอบจากบอร์ด** — มีค่าที่สุดตอนนี้ หลายฟีเจอร์ผ่านบน PC แต่ยังไม่ได้รันบนบอร์ดจริง
   ([สถานะ](docs/th/14-testing-and-status.md)) เปิด issue ด้วยแบบฟอร์ม *Board test report*
2. **รายงาน bug** — ใช้แบบฟอร์ม *Bug report* ใส่เวอร์ชันเฟิร์มแวร์และ serial log ตั้งแต่บูต
3. **เอกสาร** — แก้ไขและแปล ให้ `docs/en` และ `docs/th` ตรงกันเสมอ
4. **โค้ด** — แก้ bug และเพิ่มฟีเจอร์ ถ้าใหญ่กว่าการแก้เล็ก ๆ ให้เปิด issue คุยแนวทางก่อน
5. **สื่อการสอน** — ใบงานแล็บ สไลด์ และรายงานโครงงานที่ใช้ได้ผลในชั้นเรียนของคุณ
   ([การเรียนและการสอน](docs/th/17-learning-and-teaching.md#177-ส่งกลับมาแบ่งปัน))

เพิ่งเริ่มใช้ GitHub หรือเพิ่งเริ่มเรียนระบบฝังตัว? ถามคำถามใน issue ได้เลย ไม่มีใครคาดหวังรายงานที่สมบูรณ์แบบตั้งแต่ครั้งแรก

### เตรียมเครื่อง

- ModusToolbox 3.6, บอร์ด และรัน `bash tools/setup.sh` หนึ่งครั้ง ([เริ่มต้นใช้งาน](docs/th/01-getting-started.md))
- ไม่มีบอร์ดก็ยังพัฒนา service ของ CM33 หน้าเว็บ และ AI engine ได้ส่วนใหญ่: `bash tests/host/run.sh`,
  `python3 tools/dashboard_mock_server.py`, `python3 tools/mqtt_board_sim.py`

### เช็กลิสต์ก่อนส่ง pull request

- [ ] หนึ่ง pull request หนึ่งเรื่อง มีชื่อและคำอธิบายชัด (ทำอะไร ทำไม ทดสอบอย่างไร)
- [ ] `bash tests/host/run.sh` ผ่าน และพฤติกรรมใหม่มีการทดสอบใน `tests/host/` ถ้าทำได้
- [ ] `make build` ไม่มี warning ใหม่ (`-Wall -Wextra`); GCC 14 ไม่ยอมรับ implicit declaration
- [ ] ทำตามกติกาหลักใน[คู่มือนักพัฒนา](docs/th/13-developer-guide.md#132-กติกาหลัก): หนึ่งบัสหนึ่งเจ้าของ,
      เพิ่ม `APP_SHARED_VERSION` เมื่อโครงสร้างร่วมเปลี่ยน, ไม่ใช้ `%f`, ตัดข้อความแบบปลอดภัยกับ UTF-8,
      เขียน flash ผ่าน `storage_*`/`settings_*` เท่านั้น
- [ ] แก้หน้าเว็บ: แก้ `proj_cm33_ns/web/*` รัน `python3 tools/embed_web.py` แล้ว commit ทั้งคู่
- [ ] แก้ feature ของ Edge AI: แก้ C, JavaScript และ Python พร้อมกัน และ `python3 tests/host/ai_parity.py` ผ่าน
- [ ] สิ่งที่ผู้ใช้เห็น: อัปเดต `CHANGELOG.md` และเอกสาร **ทั้งสองภาษา** (เขียนภาษาเดียวสั้น ๆ ก็ได้ ผู้ดูแลช่วยแปล)
- [ ] บอกว่าทดสอบบนบอร์ดจริงหรือไม่ และอย่างไร

### ไลเซนส์ของสิ่งที่ส่งมา

การส่ง contribution ถือว่ายอมให้ใช้ภายใต้ Apache License 2.0 ตามข้อ 5 ของไลเซนส์ อย่าส่งโค้ดที่คุณไม่มีสิทธิ์ให้ไลเซนส์แบบนี้
และเพิ่มบรรทัดใน `docs/CREDITS.md` เมื่อนำของจากโปรเจกต์อื่นเข้ามา

### มารยาท

สุภาพและสร้างสรรค์ ยินดีรับคำถามจากนิสิตเสมอ — ไม่มีคำถามไหนโง่
