---
name: Hardware test report / port
about: Tell us what works on a real camera (same model, or another model)
labels: hardware
---

**Camera / firmware / CHDK build:**
**Release or commit tested:**

Tick what you saw working on the camera (see `docs/LIMITATIONS.md`):
- [ ] front-end menu, WAD / PWAD / DEH choice
- [ ] vanilla engine: levels, saves, sound, music
- [ ] Boom engine: levels, saves, sound, music, next/previous weapon
- [ ] on-screen keyboard
- [ ] Settings: CPU fault trap switch, MPU guard switch (`A/DOOMTRAP.TEST`, `A/DOOMGUARD.TEST`)
- [ ] battery / clock display
- [ ] RAM MAP (attach `A/RAMMAP.TXT`)

**Porting to another model?** list the constants you changed (`docs/PORTING.md` section 2) and what still fails.
