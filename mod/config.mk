NAME := ZeldaSS_Online
PROGRAM_ID := 01002DA013484000
MODRELAY_NATIVE_TRANSPORT := 1
MODRELAY_IMGUI := 1
# Both NVN frames must be able to grow alongside the font atlas. At 4K the
# middle of the enemy checklist can exhaust 4 MiB and hide the entire Hub.
MODRELAY_IMGUI_HEAP := 0x800000
# Emulator layout: <title>/<mod>/exefs/subsdk9.
OUT = $(DIST)/Emulator/$(NAME)/exefs
