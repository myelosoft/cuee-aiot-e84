## What and why / ทำอะไร ทำไม

<!-- One topic per pull request. Link the issue if there is one: Fixes #123 -->

## How was it tested? / ทดสอบอย่างไร

- [ ] `bash tests/host/run.sh` passes
- [ ] `python3 tools/check_repo.py` passes
- [ ] `make build` has no new warnings
- [ ] Tested on a real board (say which features) / ทดสอบบนบอร์ดจริง (ระบุฟีเจอร์):

## Checklist

- [ ] Web page changed → ran `python3 tools/embed_web.py` and committed `web_page.c`
- [ ] Shared-memory structure changed → bumped `APP_SHARED_VERSION`
- [ ] Edge AI features changed → C, JS and Python updated, `python3 tests/host/ai_parity.py` passes
- [ ] User-visible change → `CHANGELOG.md` and docs updated (`docs/en` and `docs/th`)
- [ ] Third-party material → licence checked and `docs/CREDITS.md` updated

By submitting this pull request I agree that my contribution is licensed under the Apache License 2.0.
