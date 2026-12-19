<!--
	Name:         cinepak.md
	Description:  The behavior of SGL and SBL functions, module cinepak (#22)
	Version:      0.2.0
	Created:      28-11-2026
	Modified:     30-11-2026
	Author:       Sebastian Toyos
-->
# Cinepak movies (CPK)

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `CPK_CompleteDisp`

`void CPK_CompleteDisp(CpkHn)`

Says that the picture CPK_IsDispTime gave has been shown, so CPK can decode the next one into the same buffer. It is called after each picture that is shown.

Measured (#251): each picture of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record): with the call after each one, all 30 pictures come one at a time and none is missed at normal speed.

//? Not measured: what happens without the call. Nothing on the console.

## `CPK_CreateGfsMovie`

`CpkHn CPK_CreateGfsMovie(CpkCreatePara *, GfsHn)`

Makes a movie from a file opened with GFS_Open, and returns its handle, or NULL if it can't. The CpkCreatePara gives the work buffer (CPK_15WORK_BSIZE or CPK_24WORK_BSIZE bytes, for the color depth that will be used), the ring buffer, and the PCM buffer for the movie's sound. With ring buffers of 4096, 16384 and 32768 bytes it returned NULL, and with 65536 and 131072 it worked. A new movie is stopped (CPK_STAT_PLAY_STOP, 0), at time 0, and CPK_GetHeader already returns an address.

Measured (#251): the 5 ring sizes and the other movies of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record).

//? Not measured: the smallest ring size (between 32769 and 65536 bytes) and what it depends on, smaller work and PCM buffers, more than one movie at once, and reading one over several frames. Nothing on the console.

## `CPK_DestroyGfsMovie`

`void CPK_DestroyGfsMovie(CpkHn)`

Ends a movie: after it the program can close its file with GFS_Close and make another one with the same buffers, as the programs of the record do one after another. It can be called at the end, after CPK_Stop and before CPK_Start.

Measured (#251): the movies of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record): up to seven in one program, each with the same buffers and played the same as the one before it at the same speed.

//? Not measured: calling it with the movie playing, and what it changes. Nothing on the console.

## `CPK_GetHeader`

`CpkHeader * CPK_GetHeader(CpkHn)`

Returns the address of the movie's header (CpkHeader), which after CPK_PreloadHeader has the FILM file's fields: film, size_header, version, width, height, color (24), the sound's channels, bits and compression, time_scale_film and sample_total. In these movies time_scale_film is 15 and sample_total is 30 with no sound and 74 with it. The sound's rate is in sound_smpling_rate's high half: 56220000 is 5622H, 22050 Hz. Before CPK_PreloadHeader it isn't NULL either.

Measured (#251): each movie of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record), against what its own FILM header holds.

//? Not measured: what it holds before CPK_PreloadHeader, and the rest of the fields. Nothing on the console.

## `CPK_GetPlayStatus`

`CpkPlayStatus CPK_GetPlayStatus(CpkHn)`

Returns the movie's state (CpkPlayStatus): 0 after CPK_CreateGfsMovie and after CPK_PreloadHeader; 2, 3 and 4 as it starts and plays (`CPK_Start`); 1 paused; and 5 at its end, 4 V-blanks after its last picture at the normal speed, and also after CPK_Stop.

Measured (#251): the "state" lines of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record).

//? Not measured: errors, so when it is -1 (CPK_STAT_PLAY_ERR_STOP). Nothing on the console.

## `CPK_GetTime`

`int32_t CPK_GetTime(CpkHn)`

Returns the movie's time, in units of its time_scale_film (15 a second here): it is 0 with the first picture, one more with each of the next, and 30 once the movie has ended. It doesn't change during a pause: it moved 0 in 10 frames. At a speed too high to show every picture, the time skips some (12 in the record).

Measured (#251): each picture of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record), the end of each play, and its pause.

//? Not measured: other time scales. Nothing on the console.

## `CPK_Init`

`bool CPK_Init(void)`

Starts CPK, and returns 1 (true). The program also has to call CPK_VblIn in every V-blank, as SaturnRingLib does.

Measured (#251): native emulator, commit 31809f2a, Sega's CPK (LIBCPK.A), with GFS (LIBCD.A) and SND (LIBSND.A) linked: once in each of the 6 programs of [`records/cpk.txt`](records/cpk.txt). That file has the movies, made with ffmpeg and nothing from Sega, and what each program printed: the calls, the state when it changes, and each picture with the V-blanks so far, its CPK_GetTime and its CRC-32. A decoder written from the format's public description and the rules of CPK_SetDecodeAddr, CPK_SetColor and CPK_Task gives the 90 CRC-32s of the one-strip and two-strip movies: 30 pictures of each with 15 bits, 27 of the one with sound and 3 with 24 bits. With green rounded the other way it gives none of them.

//? Not measured: what it changes, a second call, and what it returns when it fails. Nothing on the console.

## `CPK_IsDispTime`

`bool CPK_IsDispTime(CpkHn)`

Returns true when a decoded picture is due. The program then shows it and calls CPK_CompleteDisp. With the picture rate at 15 and CPK_Task, CPK_IsDispTime and slSynch called once a frame, the first picture was due 2 or 3 V-blanks after the loop started, and each one after that 4 V-blanks after the one before it (3 for the second one). CPK_SetSpeed changes the pace, and the movie with sound follows its own time.

Measured (#251): each picture of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record) has the V-blanks from the start of the loop and its time.

//? Not measured: exactly when a picture becomes due, other picture rates, and the pace on a 50 Hz machine. Nothing on the console.

## `CPK_Pause`

`bool CPK_Pause(CpkHn, CpkPauseCmd)`

Pauses the movie or goes on with it, and returns 1:

- CPK_PAUSE_ON_AT_ONCE (0): it is paused (state 1) at once. In the next 20 frames no picture was due and the time didn't move.
- CPK_PAUSE_OFF (2): it goes on (state 4), from the picture after the last one that was due, with its time.
- CPK_PAUSE_ON_KEYFRAME (1): it goes on until it reaches a key frame. In a movie with ffmpeg's key frames it showed three more pictures (times 10, 11 and 12) and then was paused.

Called before CPK_Start it returned 0 and did nothing: the state was still 0, and CPK_Start played the movie as usual.

Measured (#251): the movie with sound and the last part of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record).

//? Not measured: the sound during a pause. Nothing on the console.

## `CPK_PreloadHeader`

`int32_t CPK_PreloadHeader(CpkHn)`

Reads the movie's header and returns 2048 (one sector, the size of both headers here: 544 and 1248 bytes), without starting the movie: it stays stopped. Then CPK_GetHeader gives the movie's size and timing before CPK_Start.

Measured (#251): each movie of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record).

//? Not measured: a header larger than a sector, an error, and CPK_Start without it. Nothing on the console.

## `CPK_SetColor`

`void CPK_SetColor(CpkHn, CpkColorType)`

Chooses the pictures' color depth, before CPK_Start:

- CPK_COLOR_15BIT: 2 bytes a pixel, 8000H plus red in bits 4 to 0, green in 9 to 5 and blue in 14 to 10. Each channel is its 8 bits divided by 8, rounded down.
- CPK_COLOR_24BIT: 4 bytes a pixel: 80H, blue, green and red.

Each channel comes from Cinepak's Y, U and V (U and V are signed bytes), kept from 0 to 255: red is Y + 2 V, blue is Y + 2 U, and green is Y - U / 2 - V, rounded down, as Y - ((U + 1) >> 1) - V gives it. With U / 2 truncated or rounded down by itself instead, no picture is the same.

Measured (#251): the 87 pictures with 15 bits and the 3 with 24 of CPK_Init's record, [`records/cpk.txt`](records/cpk.txt): each one's CRC-32 is the one from a decoder that uses these formulas. The green formula was found in two pictures of another movie printed whole: it gives the green of their 697 colors, and truncating U / 2 misses 35 of them.

//? Not measured: calling it after CPK_Start. Nothing on the console.

## `CPK_SetDecodeAddr`

`void CPK_SetDecodeAddr(CpkHn, void *, int32_t)`

Says where the pictures are decoded, and how many bytes there are from one line to the next. Only each line's pixels are written. With 320 bytes a line and 15 bits, nothing after the picture changed, and with 512 a line, the first 320 of each changed and the other 192 didn't.

Measured (#251): CPK_Init's record, [`records/cpk.txt`](records/cpk.txt): in 15 bits every picture of NOSND.CPK into 320 byte lines, the whole buffer after it checked, and one into 512 byte lines, each byte checked; in 24 bits, three pictures into 640 byte lines. The buffer was filled with 5A before.

//? Not measured: an address or a line size that isn't a multiple of 4, VDP2 VRAM, and changing it while the movie plays. Nothing on the console.

## `CPK_SetPan`

`void CPK_SetPan(CpkHn, int32_t)`

Sets the pan of the movie's sound. Together with CPK_SetVolume(3), CPK_SetPan(5) changed the word at 16H of slot 0 from E000 to 6500 (`CPK_SetVolume`): its bits 12 to 8, DIPAN (ST-077-R2), went from 0 to 5.

Measured (#251): the same run as CPK_SetVolume's.

//? Not measured: other pans, the calls one by one, and a stereo movie. Nothing on the console.

## `CPK_SetSpeed`

`void CPK_SetSpeed(CpkHn, int32_t, bool)`

Sets how fast the movie plays, called after CPK_Start in these runs. The second argument is the speed in 1024ths: 1024 is the normal speed, and so is 0. A picture is due every 4 V-blanks at 1024 or 0, every 8 at 512, every 16 at 256 and every 2 at 2048, so the movie's end is at V-blank 121 or 122, 241, 481 and 62. At 4096 one is due every V-blank, and the movie ended at V-blank 33. At 65536 it also ended as fast as it could, 28 pictures shown, at V-blank 31.

Measured (#251): the speeds of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record), one movie each and with no sound, with the third argument at FALSE: every picture shown, with its V-blank, time and end.

//? Not measured: the third argument (sound at other speeds), negative speeds, and changing it while playing. Nothing on the console.

## `CPK_SetVolume`

`void CPK_SetVolume(CpkHn, int32_t)`

Sets the volume of the movie's sound. Together with CPK_SetPan(5), CPK_SetVolume(3) changed the word at 16H of the SCSP slot that plays it (slot 0) from E000 to 6500: its high 3 bits, DISDL (ST-077-R2), went from 7 to 3.

Measured (#251): the movie with sound of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record), with Sega's sound driver running, the slot read before the two calls and after two more pictures. Only one change of the two together was measured.

//? Not measured: other volumes, the calls one by one, and whether the sound is right. Nothing on the console.

## `CPK_Start`

`void CPK_Start(CpkHn)`

Starts playing the movie. The state is CPK_STAT_PLAY_START (2) when the call returns, and after CPK_Task it goes to CPK_STAT_PLAY_HEADER (3) in the same frame, and then to CPK_STAT_PLAY_TIME (4) one or two frames later. After the end it starts again: the state was 2 when the call returned, and after ten frames, with CPK_Task called in each one and nothing shown, it was 3 and the time 0.

Measured (#251): each play of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record), and the play after the end in its last part.

//? Not measured: that a movie started again plays to its end, and CPK_Start with it already playing. Nothing on the console.

## `CPK_Stop`

`void CPK_Stop(CpkHn)`

Stops the movie: the state is 5 (CPK_STAT_PLAY_END) right away, and the time stays as it was (3 after three pictures). After it CPK_DestroyGfsMovie works as usual.

Measured (#251): two calls after one and three pictures in [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record).

//? Not measured: playing again after it, and the movie's sound. Nothing on the console.

## `CPK_Task`

`void CPK_Task(CpkHn)`

Does the movie's work: the program calls it all the time, once a frame here. It reads the file into the ring buffer, decodes the next picture into CPK_SetDecodeAddr's buffer, and changes the state (`CPK_GetPlayStatus`).

Pictures are decoded as the public description of Cinepak says, with keyframes and the pictures after them, one or two strips, and the 12 bit codebooks (6 byte entries) of ffmpeg's encoder. It has two limits:

- **Two strips at most.** In a movie whose pictures have three strips from the third on, only the first 2 of its 30 pictures were right. In the third picture, with the same strip sizes and codebooks, the second strip's 79 blocks with V4 vectors were all drawn with the third strip's V4 codebook. Its 29 V1 blocks were right, and so were the first strip and, when each strip is put at its number times its own height, the third one. CPK_15WORK_BSIZE (8652 bytes) holds two pairs of 2048 byte codebooks (CPK_BSIZE_CODE1BOOK) and not three.
- **Chunks at even addresses.** Once ffmpeg's pictures had a chunk with an odd size, the next chunk was at an odd address and the master SH-2 took an address error inside CPK. The other movies have zero bytes added after each chunk's data so that its size is a multiple of 4, and they all play.

Measured (#251): CPK_Init's record, [`records/cpk.txt`](records/cpk.txt): the 90 pictures of the one-strip and two-strip movies. The three-strip and odd-chunk movies are in its last part. Where a strip starts when its top is 0 and it isn't the first one can't be told apart in the movies that are right: their two strips have the same height, so its number times its own height and the end of the one before give the same place.

//? Not measured: 8 bit codebooks (4 byte entries), movies that aren't a multiple of 4 wide or high, the smallest alignment it needs (chunks were at multiples of 4 here), and how the decoding is shared out over the frames. Nothing on the console.
//? Not measured: the three strips' pictures as a rule, and whether the decoding uses the slave SH-2.

## `CPK_VblIn`

`void CPK_VblIn(void)`

Counts time for CPK: it is called in every V-blank, for instance by slIntFunction, and needs no handle. All the runs of [`records/cpk.txt`](records/cpk.txt) (CPK_Init's record) call it so.

Measured (#251): CPK_GetTime's and CPK_IsDispTime's records, on movies played with it.

//? Not measured: what happens without it, and what it changes. Nothing on the console.
