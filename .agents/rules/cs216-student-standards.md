---
description: CS-216 Data Structures project constraints — Zero-STL, student-sized simplicity, and viva clarity.
---

# CS-216 Project Guardrails

1. **Strict Zero-STL:** Never include `<vector>`, `<list>`, `<forward_list>`, `<deque>`, `<array>`, `<stack>`, `<queue>`, `<set>`, `<unordered_set>`, `<map>`, `<unordered_map>`, `<algorithm>`, `<numeric>`, `<regex>`, `<filesystem>`, `<sstream>`, `<string>`, `<cstring>`, or `<cctype>` in `modules/` or `src/`.
2. **Keep Code Small & Viva-Defensible:** Prefer clean, textbook-level implementations that a 3rd-semester student can explain in 2 minutes. Avoid speculative heuristics, complex threading, external API clients, or multi-thousand-line UI abstractions.
3. **Single Clean Light UI:** Keep the SFML GUI uncluttered and Light-mode only; do not reintroduce dark mode or secondary drawers/panels unless explicitly asked.
4. **No Stale Comments or Branding:** Whenever corpus size, features, or modules change, update inline header comments and `README.md` in the same change so numbers and behavior stay 100% accurate.
5. **Verify Every Change:** Run `.\build.bat` (0 warnings), `.\test_runner.exe` (0 failures), and a Zero-STL header scan before reporting completion.
