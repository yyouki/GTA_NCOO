LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_CPP_EXTENSION := .cpp .cc
LOCAL_SRC_FILES := main.cpp mod/logger.cpp
LOCAL_LDLIBS += -llog

# ARM32 and ARM64 use different module names so AML can load the right binary.
ifeq ($(TARGET_ARCH_ABI),armeabi-v7a)
    LOCAL_MODULE := NCOO
    LOCAL_CFLAGS += -mfloat-abi=softfp -mfpu=neon
else ifeq ($(TARGET_ARCH_ABI),arm64-v8a)
    LOCAL_MODULE := NCOO64
    # AArch64 has NEON as part of the architecture; no -mfpu flag is needed.
else
    $(error Unsupported TARGET_ARCH_ABI: $(TARGET_ARCH_ABI))
endif

# Keep common compiler flags separate from ARM32-only ABI flags.
LOCAL_CFLAGS += -O2 -DNDEBUG -std=c++17

include $(BUILD_SHARED_LIBRARY)
