; Version and build time for this kernel image.
; The console banner and the editor About box read these bytes.
; The x64 image has its own copy, so the two builds can differ.

        AREA |.rdata|, DATA, READONLY, ALIGN=3

        EXPORT kernel_version
        EXPORT kernel_built
        EXPORT kernel_console

kernel_version  DCB     "2.8.4", 0
        ALIGN   8
kernel_built    DCB     "Dec 2, 2026 3:19 PM", 0
        ALIGN   8
kernel_console  DCB     "EditForthWin Arm64", 0
        ALIGN   8

        END
