#!/bin/sh
# Host tests for the Melodrum logic ports. Needs only a C compiler.
set -e
cd "$(dirname "$0")/.."
cc -std=c99 -Wall -Wextra -Werror -Isrc tests/host_test.c src/melogen.c src/drummap.c -o /tmp/melodrum_host_test
/tmp/melodrum_host_test
cc -std=c99 -Wall -Wextra -Werror -Itests/stub -Isrc tests/stub/smoke.c src/main.c src/ui.c src/melogen.c src/drummap.c -o /tmp/melodrum_smoke
/tmp/melodrum_smoke
