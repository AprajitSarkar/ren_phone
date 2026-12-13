# Cross: make CC=arm-rockchip830-linux-uclibcgnueabihf-gcc LDFLAGS=-static
CC ?= gcc
CFLAGS = -O2 -w -fsigned-char -fno-strict-aliasing -fcommon -DCMAP256 -DDOOM_SWAP_RB=0 -Desp32_wad_file=stdc_wad_file -Ishim -Icore -I. -include esp_heap_caps.h

doom: dg_luckfox.c port_files.c vtx.h vframe.h splink.h core/*.c core/*.h
	$(CC) $(CFLAGS) -o $@ dg_luckfox.c port_files.c core/*.c $(LDFLAGS) -lm -lpthread
clean:
	rm -f doom
