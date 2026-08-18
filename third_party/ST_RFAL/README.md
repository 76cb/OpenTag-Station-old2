# ST RFAL vendor boundary

No vendor source is present yet.

The project will import an exact ST `STSW-ST25RFAL002` release only after its
version, archive checksum, and SLA0051 redistribution obligations are recorded.
Vendor files remain unmodified in this directory. The ESP32-S3 adaptation lives
under `src/platform/rfal/`.

Do not substitute a different NFC controller library here. The only supported
reader architecture is ST25R3916B plus RFAL.
