# the-damn-small-bili build rules
#
# Windows 自签名启动校验默认开启：
#   make win                  # 开启：启动时校验自身 Authenticode 签名与固定证书
#   make win SELF_VERIFY=0    # 关闭：跳过启动校验
#
CC = i686-w64-mingw32-gcc
WINDRES ?= i686-w64-mingw32-windres
OBJCOPY ?= i686-w64-mingw32-objcopy

SELF_VERIFY ?= 1
ZLIB_DIR ?= /usr/i686-w64-mingw32
ZLIB_CFLAGS ?= -I$(ZLIB_DIR)/include
ZLIB_LIBS ?= $(ZLIB_DIR)/lib/libz.a

ifeq ($(SELF_VERIFY),1)
  VERIFY_FLAGS := -DBILI_SELF_VERIFY=1
else ifeq ($(SELF_VERIFY),0)
  VERIFY_FLAGS := -DBILI_SELF_VERIFY=0
else
  $(error SELF_VERIFY must be 1 (enabled) or 0 (disabled))
endif

WIN_CFLAGS := -std=gnu99 -O2 -DBILI_EMBED_FONT -mwindows -static -s $(VERIFY_FLAGS) $(ZLIB_CFLAGS)
WIN_LIBS := $(ZLIB_LIBS) -lgdi32 -luser32 -lwininet -lwinhttp -lws2_32 -lmfplat -lmfreadwrite -lmfuuid \
	-lole32 -loleaut32 -lshlwapi -luuid -ladvapi32 -lshell32 -lwinmm -lstrmiids -ldxguid -lmsacm32 \
	-lwintrust -lcrypt32 -ld3d9 -ldxva2 -lsetupapi -lhid -lm

BUILD_DIR := build

.PHONY: all win apk clean

all: win

win: the-damn-small-bili-win.exe

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/font16_win.o: font16.bin | $(BUILD_DIR)
	$(OBJCOPY) -I binary -O pe-i386 -B i386 $< $@

$(BUILD_DIR)/app_win.o: app.rc app.ico app.manifest | $(BUILD_DIR)
	$(WINDRES) app.rc $@

the-damn-small-bili-win.exe: gui.c $(BUILD_DIR)/font16_win.o $(BUILD_DIR)/app_win.o
	$(CC) $(WIN_CFLAGS) -o $@ gui.c $(BUILD_DIR)/font16_win.o $(BUILD_DIR)/app_win.o $(WIN_LIBS)

apk:
	sh apk/build.sh

clean:
	rm -rf $(BUILD_DIR)