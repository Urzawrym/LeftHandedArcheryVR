#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
python -m ziglang cc -target x86_64-windows-gnu -O2 -g0 -shared -Wall -Wextra -Werror plugin.c -o ../../SKSE/Plugins/LeftHandedArcheryVR.dll -lshell32
cc -Wall -Wextra -Werror test_policy.c -o /tmp/lha-policy-test
/tmp/lha-policy-test
cc -Wall -Wextra -Werror test_gate.c -o /tmp/lha-gate-test
/tmp/lha-gate-test
cc -Wall -Wextra -Werror test_activate.c -o /tmp/lha-activate-test
/tmp/lha-activate-test
cc -Wall -Wextra -Werror test_hand_ids.c -o /tmp/lha-hand-ids-test
/tmp/lha-hand-ids-test
cc -Wall -Wextra -Werror test_targeting.c -o /tmp/lha-targeting-test
/tmp/lha-targeting-test
cc -Wall -Wextra -Werror test_anchor_stub.c -o /tmp/lha-anchor-stub-test
/tmp/lha-anchor-stub-test
cc -Wall -Wextra -Werror test_glyph_stub.c -o /tmp/lha-glyph-stub-test
/tmp/lha-glyph-stub-test

cc -Wall -Wextra -Werror test_refresh.c -o /tmp/lha-refresh-test
/tmp/lha-refresh-test

cc -Wall -Wextra -Werror test_menu_input.c -o /tmp/lha-menu-input-test
/tmp/lha-menu-input-test

cc -Wall -Wextra -Werror test_spellwheel.c -o /tmp/lha-spellwheel-test
/tmp/lha-spellwheel-test

cc -Wall -Wextra -Werror test_controller.c -o /tmp/lha-controller-test
/tmp/lha-controller-test
