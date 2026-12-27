# `.bos` / `.bdb` File Format & BriansDB Integration Specification

## Binary Container Header (`BOSContainerHeader`)

| Offset | Size | Field | Description |
|---|---|---|---|
| `0x00` | 4 B | `magic` | `42 4F 53 01` (`"BOS\x01"`) |
| `0x04` | 1 B | `doc_type` | `0x01` Word, `0x02` Sheets, `0x03` Slides, `0x04` Mail |
| `0x05` | 1 B | `flags` | Bit 0: `IGDC_ENABLED`, Bit 1: `CHACHA20_ENCRYPTED` |
| `0x06` | 2 B | `reserved` | Zero-padded alignment |
| `0x08` | 8 B | `raw_byte_size` | Exact uncompressed canonical stream size |
| `0x10` | 8 B | `compressed_byte_size` | Payload size after IGDC block-swapping + Elias-Gamma coding |
| `0x18` | 8 B | `checksum_xxh64` | 64-bit integrity hash verified before decompression |
| `0x20` | Variable | `igdc_payload` | Segmented IGDC streams routed by data topology |
