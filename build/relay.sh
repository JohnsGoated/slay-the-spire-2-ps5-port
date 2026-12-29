#!/bin/bash
# Builds the trophy helper for the payload loader. Result: out/app-game/clr/trophy_relay.elf
R=$(cd "$(dirname "$0")/.." && pwd); export PS5_PAYLOAD_SDK=/root/sts2/vk/.deps/native/ps5-payload-sdk PATH=/usr/lib/llvm-18/bin:$PATH; mkdir -p /tmp/relay; cp $R/port/trophies/* /tmp/relay; cd /tmp/relay
$PS5_PAYLOAD_SDK/bin/prospero-clang -O2 -Wall -DJOB='"/data/homebrew/PPSA57202/user/trophies"' -o relay.elf trophy_relay.c -lSceNotification && $PS5_PAYLOAD_SDK/bin/prospero-strip relay.elf && cp relay.elf $R/out/app-game/clr/trophy_relay.elf && ls -la relay.elf
