<!--
	Name:         cd.md
	Description:  The behavior of SGL and SBL functions, module cd (#22)
	Version:      0.2.1
	Created:      28-11-2026
	Modified:     29-12-2026
	Author:       Sebastian Toyos
-->
# CD: GFS files and CDC

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `CDC_CdInit`

`int32_t CDC_CdInit(int32_t, int32_t, int32_t, int32_t)`

Initializes the CD system: it sends the CD block's command 04H with the four arguments as they are. CR1 is 0400H with the first argument in its low byte, CR2 is the second, CR3 is 0, and CR4 has the third in its high byte and the fourth in its low one. (0, 0, 5, 15), SaturnRingLib's arguments, give 0400 0000 0000 050F. It returns 0 once the command has been answered. With the first argument at 1, the software reset, the call also waits for the reset. It took 116365 cycles instead of about 10400, and it wrote FFBE and then 0BE1 to HIRQ, not the usual FFFE. After it the drive was still in STANDBY, as before.

**How the CDC calls here send a command.** Before each command, HIRQ is written with FFFE, which clears only CMOK. Then come CR1 to CR4, CR4 last, and the call waits for the answer. HIRQMASK isn't written. A position, in a CdcPos or in either end of a CdcPly, takes 24 bits: CR1's low byte (CR3's for the end of a play) and then the next register:

| ptype | the 24 bits |
|---|---|
| CDC_PTYPE_DFL, CDC_PTYPE_END | 0 |
| CDC_PTYPE_FAD | 800000H plus the frame address, or plus the number of sectors for the end of a play |
| CDC_PTYPE_TNO | the track times 256, plus the index |
| CDC_PTYPE_NOCHG | FFFFFFH |

Measured (#251, again for #1109): native emulator, chevoz a9ed3799 with the console's drive, Sega's CDC (in LIBCD.A) linked, on a disc with two CD-DA tracks of the probe's own: [`records/cdc.txt`](records/cdc.txt) has 27 calls of the five functions, each with its arguments, what it returned, the commands and HIRQ writes the native traced between marks on both sides of it, and the status some frames later. The same steps without the calls send no command. The table and the five functions' rules, written again from this text, give the commands of the 27 calls, and they don't when a frame address has no 800000H, when pmode is cut to its low 4 bits, when NOCHG is 0, or when CdInit's last two arguments are swapped. On 31809f2a, where the record was first taken, the calls returned the same and sent the same words; the statuses after them differ with what the native's CD block has learnt since.

**What of a status doesn't hang on the drive's time (#1109).** The native takes a time to seek that no console has given, so where a play has got to some frames after its call is the native's own. The record marks those fields with "//? seek time", from the same program on a drive that seeks at once. What the drive goes through, in order and with no times, is the same on both: [`records/cdc_states.txt`](records/cdc_states.txt), 10 plays and seeks, each with every change of the report until it pauses. //? Neither is measured on the console.

//? Not measured: what each argument changes in the CD block (the native's CD block doesn't emulate all of it), the first argument's other values, and the third and fourth ones with a read that fails. Nothing on the console.

## `CDC_CdPlay`

`int32_t CDC_CdPlay(CdcPly *)`

Starts playing from one position to another: it sends the CD block's command 10H. CR1 is 1000H plus the start position's high byte, CR2 its low word, CR3 the play mode (pmode) in its high byte with the end position's high byte in its low one, and CR4 the end position's low word (`CDC_CdInit` has the positions). pmode goes as it is, all 8 bits (0, 1, 15, 127 and 128). So track 2 index 1 to track 3 index 1 is 1000 0201 0000 0301, and 60 sectors from 352, repeated as mode 15 does, are 1080 0160 0F80 003C.

It returns 0 once the command has been answered, and -5 when the CD block rejects it. A start by frame address with an end by track was rejected, after it was sent as usual. A track that isn't on the disc (9) returned 0. The play starts after the call returned: 60 frames later the status was PLAY.

The status in the record shows what each play did on the native. It seeks (SEEK) to the start, plays the part given and pauses at its end (PAUSE). With mode 1 the part was played again, with a seek back to its start, flgrep had 1 from that seek on, and then it paused. With mode 15 it repeated without end, a seek before each time and flgrep one more at each. A play whose end is a track goes on to where the next track's index 1 starts, through that track's index 0 (the pause before it, which the report gives as the next track's), or to the lead-out (tno AAH) after the last one. With both positions at NOCHG it went on from where it was.

Measured (#251): 14 plays of [`records/cdc.txt`](records/cdc.txt), in CDC_CdInit's record.

//? Not measured: what the CD block does with pmode's bit 7 (not moving the pickup) and with the other modes, the moment the sound starts, and playing data sectors through the CD block's filters. Nothing on the console.

## `CDC_CdSeek`

`int32_t CDC_CdSeek(CdcPos *)`

Moves the pickup to a position: it sends the CD block's command 11H. CR1 is 1100H plus the position's high byte, CR2 its low word, and CR3 and CR4 are 0 (`CDC_CdInit` has the positions). It returns 0 once the command has been answered. On the native:

- With a track and index, or a frame address, the drive is paused there: track 2 index 1 gave 342 (its start), and 600 gave 600, as track 3 index 0: it is in the pause before track 3's index 1, at 642.
- With CDC_PTYPE_DFL or CDC_PTYPE_END, 1100 0000 0000 0000, the drive stops: STANDBY, with the report's fields at FF and fad at 16777215. SaturnRingLib stops the music this way.
- With CDC_PTYPE_NOCHG, 11FF FFFF 0000 0000, it stayed paused where it was.

Measured (#251): 6 seeks of [`records/cdc.txt`](records/cdc.txt), in CDC_CdInit's record.

//? Not measured: CDC_PTYPE_NOCHG while it plays (a pause), and a frame address past the disc's end: 75000 left the drive paused at the end of the disc, 942, where it already was. Nothing on the console.

## `CDC_GetCurStat`

`int32_t CDC_GetCurStat(CdcStat *)`

Reads the drive's state: it sends the CD block's command 00H, with CR1 to CR4 at 0, and writes the answer into the CdcStat: status (one of CDC_ST_PAUSE, _PLAY, _STANDBY and the others in interface.json) and the report's flgrep, ctladr, tno, idx and fad. It returns 0. Playing track 3, for instance, gave status 3 (PLAY), flgrep 0, ctladr 1 (01H: an audio track), tno 3, idx 1 and fad 716. Paused on the data track gave status 1, flgrep 0, ctladr 41H, tno 1 and idx 1 (//? flgrep was 80H there on 31809f2a: whether the console sets its bit 7 in a pause isn't settled). With no position (STANDBY), flgrep, ctladr, tno and idx are FF and fad is 16777215 (FFFFFFH).

Measured (#251): a status after each step of [`records/cdc.txt`](records/cdc.txt), in CDC_CdInit's record, with the structure filled with 5A before each one, and one call with its command in the record.

//? Not measured: the tray open, no disc, and the bits a periodic answer adds (CDC_ST_PERI). Nothing on the console.

## `CDC_TgetToc`

`int32_t CDC_TgetToc(uint32_t *)`

Reads the disc's table of contents into 102 longwords: it sends the CD block's command 02H, reads the 102 longwords, and ends the transfer with command 06H. It writes FFFE (CMOK) and FFFD (DRDY) to HIRQ before each of the two commands, and returns 0. It writes nothing past the 102 longwords.

Entry n (0 for track 1) has the track's control and address byte in its high byte and the frame address where its index 1 starts in the other three: with the probe's disc, 41000096 (data, 150), 01000156 (audio, 342) and 01000282 (audio, 642). The tracks that aren't on the disc are FFFFFFFF. Entry 99 is the first track's (41010000: its control and address byte, and its number), entry 100 is the last track's (01030000), and entry 101 is the lead-out's (010003AE: 942).

Measured (#251): one call with a buffer of 104 longwords at 5A5A5A5A, in [`records/cdc.txt`](records/cdc.txt), in CDC_CdInit's record (its first four longwords and the last six).

//? Not measured: entries 4 to 97 one by one (only 0 to 3 and 98 on are in the record), and another disc. Nothing on the console.

## `GFS_ByteToSct`

`int32_t GFS_ByteToSct(GfsHn, int32_t)`

Returns the number of sectors that many bytes take up, rounded up: 0 for 0, 1 for 1 to 2048, 2 for 2049 to 4096, 3 for 5000 and 101 for 204810. For -1 it returns 0. Negative numbers follow one rule with the others: n + 2047, taken as a 32-bit number without a sign, divided by 2048 and rounded down. So -1 to -2047 give 0, -2048 and -2049 give 2097151, -4096 gives 2097150 and -100000 gives 2097104; 80000000H and 7FFFFFFFH give 1048576, and 7FFFF800H gives 1048575.

Measured (#251): 9 values with a file of 2048 byte sectors, in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "byte to sector": 9 more, negative and at the ends of 32 bits.

//? Not measured: other sector sizes (the probe's disc tool writes only files of 2048 byte sectors).

## `GFS_Close`

`void GFS_Close(GfsHn)`

Closes the file, so that its place can be used for another one (`GFS_Open`).

Closing a file twice counts twice: after it, four files could be open at once with 4 in GFS_Init, one more than before (GFS_Init: three). A file can be closed while a GFS_NwFread on it is going on: after one GFS_NwExecOne and the close, GFS_Load, GFS_Open and GFS_Fread of other files read their bytes.

Measured (#251): three files open at once, closed, and one more opened, in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the parts "close twice" and "a read going on".

## `GFS_Fread`

`int32_t GFS_Fread(GfsHn, int32_t, void *, int32_t)`

Reads up to the given number of sectors from the file's place, and not past its end, into the buffer, and waits until they are there. It returns the number of bytes it wrote: the smallest of the size given, the bytes of those sectors, and the bytes left in the file. It writes nothing after them, not even the rest of the last sector. The place moves on by the sectors it read, however many bytes were asked for: 2 sectors with a size of 3000 wrote 3000 bytes and moved on 2. At the end of the file, and for 0 sectors, it returns 0. With a size below a sector and several sectors (2 sectors and 1000 or 1 byte, 3 and 100 or 2047) it writes the bytes asked for, and the place moves on by the sectors: the next GFS_Fread reads from there, and the bytes in between are not read. A buffer at an address 2 mod 4 ends in an address error on the master SH-2 inside the call, a longword write (an odd address in GFS_Load did the same): the buffer has to be at a multiple of 4.

Measured (#251): 18 reads in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record), from a one sector read to all 101 sectors of the largest file, each with its buffer filled with 5A before and checked byte by byte against the file's formula.

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "fread less than a sector, several sectors", and the program with the buffer at 2 mod 4 at its end.

//? Not measured: errors while reading (the native's disc gives none), and the time it takes (on the native it is its CD block's, not a drive's).

## `GFS_GetDirInfo`

`int32_t GFS_GetDirInfo(int32_t, GfsDirId *)`

Writes the record (`dirrec`) of entry n of the folder in use, and returns 0: its first sector's frame address, its size in bytes, and the fields unit, gap, fn and atr. For an n that isn't in the folder (negative, past the end, or past what fit in the table) it returns GFS_ERR_FID (-10) and writes nothing. Folders have atr 128 and their own size (2048 here). Files have atr 0, but the last entry of each folder read by name, or the last one the table had room for, has atr 1: it was so for F2049.BIN in the root, SUB2.BIN in DIR1, X.BIN in DEEP, and A5000.BIN with a table of 4. unit, gap and fn were 0.

Measured (#251): the listings of [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record), of the root, DIR1 and DEEP, the root again with a table of 4 entries, and 4 entries of the root by id, where the last one listed isn't the folder's last.

//? Not measured: atr's other bits (the disc has no file with other attributes), interleaved files (unit and gap), a file number other than 0, and whether atr 1 comes from the disc's image (satdisc writes it, not Sega's tools).

## `GFS_GetFileInfo`

`void GFS_GetFileInfo(GfsHn, int32_t *, int32_t *, int32_t *, int32_t *)`

Writes four values through its pointers: the file's place in the folder it was opened from, its file number (0), its size in bytes, and its attribute (GFS_GetDirInfo's atr: 0, or 1 for the folder's last entry).

Any of the pointers can be NULL: the others are written as usual.

Measured (#251): the same 7 opens as GFS_GetFileSize, in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "NULL pointers".

//? Not measured: files with a file number (the probe's disc tool writes none), and whether a NULL pointer is skipped or written through (address 0 is the BIOS ROM, where a write shows nothing).

## `GFS_GetFileSize`

`void GFS_GetFileSize(GfsHn, int32_t *, int32_t *, int32_t *)`

Writes three values through its pointers: the sector's size (2048 in all), the number of sectors (the size in bytes divided by 2048, rounded up), and the bytes in the last one, which is 2048 when the size is a whole number of sectors. An empty file gives 2048, 0 and 2048. Any of the pointers can be NULL: the others are written as usual. A folder opened with GFS_Open gives its own size: 2048, 1 and 2048 for DIR1.

Measured (#251): files of 5000, 4096, 0, 1, 204810 (twice) and 2049 bytes, in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the parts "NULL pointers" and "open a folder".

//? Not measured: other sector sizes (mode 2 files: the probe's disc tool writes none), and whether a NULL pointer is skipped or written through (address 0 is the BIOS ROM, where a write shows nothing).

## `GFS_Init`

`int32_t GFS_Init(int32_t, void *, GfsDirTbl *)`

Starts GFS and reads the disc's root folder into the table, which becomes the folder in use. `work` is GFS_WORK_SIZE(n) bytes, where n, the first argument, is the number of files it can have open: n open at once, with every n from 1 to 24, and the next GFS_Open gives NULL (#948). GFS_Load needs one of them while it works, so with n open it returns GFS_ERR_NOHNDL (-19), and with 1 in GFS_Init it works while no file is open. A GFS_Load that ends in GFS_ERR_OFS (-15), for a negative `ofs` or one past the end, keeps the one it took, and there is one fewer until GFS_Init is called again. GFS_Init writes the whole GFS_WORK_SIZE(n) bytes. It returns how many entries of the folder are in the table: 14 for the root with its "." and "..", and 3 when the table had room for only 3 (the names past the third aren't found). It doesn't change the table's ndir. It can be called again, with the same result. SaturnRingLib takes a result of at most 2 as success.

Errors: GFS_ERR_OPENMAX (-5) for 0 and for 25 files, GFS_ERR_ALIGN (-21) for a work address that isn't a multiple of 4, and GFS_ERR_CDOPEN (-23) with the drive open.

Measured (#251): native emulator, commit 31809f2a, Sega's GFS (LIBCD.A) linked: [`records/gfs.txt`](records/gfs.txt), one program on a disc of the probe's own files, with every call it made, what it returned and what it wrote; the control is the same binary with the calls off. The rules of the 15 GFS functions, written again from this text, give the record's 17 ids, 16 loads, 18 reads, 16 seeks, 9 byte counts, the 37 positions and end checks after them, the 7 file sizes, the 7 file infos, and the bytes read in the 34 checks of the buffer. They miss when the end comes one sector later, when a read isn't cut at the file's end, when a seek can't go to the end, when a whole number of sectors counts one more, when a name's case doesn't matter, or when a load past the end is an error.

Measured (#948): native emulator, chevoz cad81ca2, Sega's GFS: [`records/gfs3.txt`](records/gfs3.txt): GFS_Init with 1 to 25 in one program, opening the same file until it gives NULL; and one call between GFS_Init(4) and the opens, ten kinds: only the two that return GFS_ERR_OFS leave 3. That is why gfs.txt, which had loaded from -1 before, opened three with 4. The tray was opened with the CD block's command 05H.

//? Not measured: the disc missing or another disc in it, and times. The native's open tray is its own model of the command. Nothing on the console.

## `GFS_IsEof`

`bool GFS_IsEof(GfsHn)`

Returns 1 when the file's place is its end, that is, its number of sectors, and 0 otherwise. It depends only on the place: it is 1 after a read that takes the last sector or after a seek to the end, and 0 again after a seek back. An empty file gives 1 when it is opened. While a GFS_NwFread goes on, the place is still the one the read started from, so it gave 0 for a read of 50 sectors from 0 in a file of 101, before and after a GFS_NwExecOne, and 0 again when the read had completed at 50.

Measured (#251): 37 calls in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "a read going on".

## `GFS_Load`

`int32_t GFS_Load(int32_t, int32_t, void *, int32_t)`

Reads a file of the folder in use by its place, from sector `ofs` on, without opening it: it writes up to `size` bytes, but not past the end of the file, and returns how many it wrote. It waits until they are there and writes nothing after them. At its end it returns 0, and so it does for an empty file and for a size of 0; past its end it returns GFS_ERR_OFS (-15) and writes nothing (A5000.BIN, of 3 sectors, from 4 and from 100, and E204810.BIN, of 101, from 102). A file larger than 8192 bytes loads the same way: all 204810 bytes of E204810.BIN, and 20000 of them from its sector 7. `size` can be any number: 1, 100, 2049 and 3000 wrote that many, or what was left. It returns GFS_ERR_FID (-10) when there is no such place (-1 and 99), and GFS_ERR_OFS (-15) when `ofs` is negative. For a folder it reads the folder itself: 2048 bytes for DIR1.

Measured (#251): 16 loads of files in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record), each checked byte by byte against the file's formula, and the error cases. In another program, the same one up to there, loading 4096 bytes at an odd address ended in an address error on the master SH-2: a longword write at an address that isn't a multiple of 4, inside the call. At an address 2 mod 4 it was the same: the buffer has to be at a multiple of 4.

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "load", and the program with GFS_Load at 2 mod 4 at its end.

With the drive open it returns -23 (GFS_ERR_CDOPEN) and writes nothing, each time it is called; right after such a call so do GFS_NameToId, GFS_Fread and GFS_Tell of a file that was already open, and GFS_Open gives NULL (#948, [`records/gfs3.txt`](records/gfs3.txt)).

//? Not measured: the time it takes (on the native it is its CD block's, not a drive's), and what it returns for a sector that can't be read: the native can't give one. A file whose record points past the end of the disc didn't end the call in about 3080 frames there.

## `GFS_LoadDir`

`int32_t GFS_LoadDir(int32_t, GfsDirTbl *)`

Reads the folder whose place in the folder in use is n into the table, and returns the number of entries it has there, its "." and ".." included: DIR1, with a folder and two files, gives 5, and with a table of 4 entries the root gives 4. The folder in use doesn't change until GFS_SetDir, unless the table is the one in use (below). 0 reads the folder in use again, and 1 the one above it. A folder whose records take more than one sector is read whole: DIRBIG, 90 files whose records take two sectors (its own record gives 4096 bytes), gave 92, and every file was found by its name and loaded. It returns GFS_ERR_FID (-10) when n isn't in the folder in use, and GFS_ERR_DIR (-6) when it is a file.

GFS keeps the address of the table in use and reads its names there. In a first version of this program, which cleared that same table before calling GFS_LoadDir, every id gave GFS_ERR_FID or GFS_ERR_DIR. So the folder to read goes in another table, or the ids are looked up before it is cleared. Read into the table in use without clearing it, as SaturnRingLib does, the folder in use changes with the call: after GFS_LoadDir(1) into it, from DIRBIG, GFS_NameToId found the root's names and no longer DIRBIG's, before any GFS_SetDir. GFS_SetDir of that table then returned 0, and the root's files loaded.

Measured (#251): the "folders" and "ids" parts of [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "a big folder".

## `GFS_NameToId`

`int32_t GFS_NameToId(int8_t *)`

Returns the place of the name in the folder in use, from 0 on ("." is 0 and ".." is 1). When there is no such name in it, it returns GFS_ERR_NEXIST (-9), and GFS_ERR_NONAME (-8) when the table in use has no names (GFS_DIR_ID). The name has to be as the folder has it, in capital letters and without the ";1": "a5000.bin", "A5000.BIN;1", "" and a name in another folder all gave -9. It finds folders too. Only a name's first 12 characters are compared, as many as a name of the disc has: ABCDEFGH.BIN, of 12, was also found as "ABCDEFGH.BINX", "ABCDEFGH.BIN;1" and "ABCDEFGH.BINABCDEFGH", while "A5000.BINXXXX", "DIRBIGXXXXXXX" and a name of 36 characters, which differ within the first 12, gave -9.

Measured (#251): 17 names in the record of GFS_Init, [`records/gfs.txt`](records/gfs.txt), and more in its folder parts.

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "names".

## `GFS_Open`

`GfsHn GFS_Open(int32_t)`

Opens the file at place n of the folder in use and returns its handle, at its sector 0. It returns NULL when n isn't in the folder (-1 and 99 measured) and when no more files can be open: three were open at once with 4 in GFS_Init, and after they were closed another one opened. An empty file opens, at its end. A folder opens as a file of its records: DIR1 gave a handle, GFS_GetFileSize gave 2048, 1 and 2048, and GFS_Fread read its 2048 bytes and moved to its end.

Measured (#251): the "open" part of [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record), and the opens of its other parts.

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "open a folder".

## `GFS_Seek`

`int32_t GFS_Seek(GfsHn, int32_t, int32_t)`

Moves the file's place, in sectors: GFS_SEEK_SET from its start, GFS_SEEK_CUR from its place, GFS_SEEK_END from its end (its number of sectors). It returns the new place. From 0 to the number of sectors is valid, so the end itself is too. Anywhere else it returns GFS_ERR_SEEK (-12), and GFS_ERR_ORG (-13) when the third argument is something else. After an error the place is the same. A read after it starts from the new place. A seek while a GFS_NwFread goes on (after one GFS_NwExecOne of a read of 50 sectors) returned the new place, 70, and GFS_Tell gave it, but the read's next GFS_NwExecOne ended in an address error on the master SH-2: a longword write into the buffer at an address that isn't a multiple of 4. So a read has to complete before a seek.

Measured (#251): 16 seeks in a file of 101 sectors, each one followed by GFS_Tell and GFS_IsEof or by a read, in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the program with the seek in "a read going on".

## `GFS_SetDir`

`int32_t GFS_SetDir(GfsDirTbl *)`

Makes the folder in the table the one in use, and returns 0: GFS_NameToId, GFS_GetDirInfo, GFS_LoadDir, GFS_Open and GFS_Load use its entries from then on. A file already open can still be read. With a table by id (GFS_DIR_ID) names aren't found (GFS_ERR_NONAME, -8), but the files can be opened and loaded by their place.

It doesn't check that the table holds a folder. A table never read, its names all 0, returned 0 too and became the folder in use: no name was found (-9, "." too), while GFS_GetDirInfo(0) returned 0, GFS_Load(2) returned 0 and GFS_Open(2) gave a handle. A table with ndir 0, and a new table after a GFS_LoadDir that failed (-10), returned 0 and no name was found. GFS_Init brought the root back.

Measured (#251): 7 calls in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record). Before each change of folder, GFS_NameToId gave the ids of the one before.

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "a table with no folder".

## `GFS_Tell`

`int32_t GFS_Tell(GfsHn)`

Returns the file's place, in sectors from its start: 0 when it has just been opened, and the number of sectors at its end. GFS_Fread and GFS_Seek move it. A GFS_NwFread moves it when it completes: during a read of 50 sectors from 0 it gave 0, before and after a GFS_NwExecOne, and 50 once the read had completed.

Measured (#251): 37 calls in [`records/gfs.txt`](records/gfs.txt) (GFS_Init's record).

Measured (#251, round 9): native emulator, commit 1129befd, Sega's GFS: [`records/gfs2.txt`](records/gfs2.txt), the part "a read going on".
