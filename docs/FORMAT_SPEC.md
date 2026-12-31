# The `.bos` file format

All numbers are little-endian. Strings are a `u32` byte length followed by UTF-8.

## Header (32 bytes)

| Offset | Size | Field | Meaning |
| --- | --- | --- | --- |
| `0x00` | 4 | `magic` | `42 4F 53 01` (`"BOS\x01"`) |
| `0x04` | 1 | `doc_type` | 1 Word, 2 Sheets, 3 Slides, 4 Mail |
| `0x05` | 1 | `flags` | Bit 0: IGDC payload. Bit 1: encrypted document. Informational |
| `0x06` | 2 | `codec` | 0 run-length, 1 IGDC, 2 stored as is. Zero in files from before version 4 |
| `0x08` | 8 | `raw_byte_size` | Size of the document stream before compression |
| `0x10` | 8 | `compressed_byte_size` | Size of the payload |
| `0x18` | 8 | `checksum_fnv1a` | 64-bit FNV-1a hash of the document stream, checked after decompression |
| `0x20` | | payload | |

The checksum finds accidental damage. It does not protect against deliberate changes; encryption does.

After the payload, version 4 adds `BOSMETA1`, title, author, and the created and modified times (`u64`, milliseconds since 1970). Older versions ignore this part, and files without it are valid.

Files are written to `<name>.part` first and then renamed, so a failed save leaves the old file intact.

## Document streams

| Stream | Starts with | Contents |
| --- | --- | --- |
| Word | (none) | The text itself, UTF-8 Markdown |
| Sheets | `BOS_WB01` | Tabs with every non-empty cell, then formulas, number formats and properties |
| Slides | `BOS_SLD2` | Slides with elements, their position and size, and properties. `BOS_SLD1` (without geometry) can be read |
| Mail | `BOS_MAL2` | Messages with all headers, both bodies, attachments and properties. `BOS_MAL1` can be read |

Properties are name/value strings, for example speaker notes, themes or mail flags. Unknown names are kept.

## Encrypted mail

The byte after `BOS_MAL2` is 1 if the rest is encrypted:

`salt[16] nonce[12] tag[16] ciphertext`

The cipher is ChaCha20-Poly1305 (RFC 8439). The key comes from the password through scrypt (RFC 7914) with N = 32768, r = 8, p = 1. Salt and nonce are random for every save. There is no way to recover a forgotten password.

Versions before 4 used an XOR scheme that offered no real protection. Such files can be read, and are encrypted properly the next time they are saved with a password.

## Reference

`core/IGDCCodecBridge.cpp` (container), `core/CryptoBox.cpp` (encryption), and `serialize_raw()` of each document class.
