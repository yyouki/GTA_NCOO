LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_CPP_EXTENSION := .cpp .cc
LOCAL_SRC_FILES := main.cpp mod/logger.cpp
LOCAL_LDLIBS += -llog

# Headers are fetched at a fixed public commit by the GitHub Actions workflow.
LOCAL_C_INCLUDES += $(LOCAL_PATH)/gtasa-android-matching/src

ifeq ($(TARGET_ARCH_ABI),armeabi-v7a)
    LOCAL_MODULE := NCOO
    LOCAL_CFLAGS += -mfloat-abi=softfp -mfpu=neon
else ifeq ($(TARGET_ARCH_ABI),arm64-v8a)
    LOCAL_MODULE := NCOO64
else
    $(error Unsupported TARGET_ARCH_ABI: $(TARGET_ARCH_ABI))
endif

LOCAL_CFLAGS += -O2 -DNDEBUG -std=c++17

include $(BUILD_SHARED_LIBRARY)
