#!/bin/bash
cd "$(dirname "$0")/.."; [ "$1" = quick ] || bash build/clrobj.sh 2>&1 | tail -30; NO_VULKAN=1 bash build/app.sh clrtest port/host/test_main.cpp /root/sts2/out/app/clr.o
mkdir -p out/app-clrtest ; cp /root/sts2/out/app/clrtest.bin out/app-clrtest/eboot.bin; mkdir -p out/app-clrtest/sce_module; cp /root/sts2/vk/runtime/libc.prx out/app-clrtest/sce_module/
