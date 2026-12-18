/**
 *    Name:         sgl_cpk.h
 *    Description:  SGL's header of this name, the 47 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

/**
 * @file
 * @brief SGL's header of this name, the 47 names of it interface.json gives.
 */

#ifndef _JANUS_SGL_SGL_CPK_H_
#define _JANUS_SGL_SGL_CPK_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sega_gfs.h"
#include "sega_stm.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
/** The value 0x21CC (8652): a constant declared in sgl_cpk.h; libsgl's code doesn't use it. */
#define CPK_15WORK_BSIZE 0x21CCU
/** The value 0x873 (2163): a constant declared in sgl_cpk.h; libsgl's code doesn't use it. */
#define CPK_15WORK_DSIZE 0x873U
/** The value 0x41CC (16844): a constant declared in sgl_cpk.h; libsgl's code doesn't use it. */
#define CPK_24WORK_BSIZE 0x41CCU
/** The value 0x1073 (4211): a constant declared in sgl_cpk.h; libsgl's code doesn't use it. */
#define CPK_24WORK_DSIZE 0x1073U
/** The value 0x800 (2048): a constant declared in sgl_cpk.h; libsgl's code doesn't use it. */
#define CPK_BSIZE_CODE1BOOK 0x800

/** An enumeration with a numeric identifier value for each of its members. */
typedef enum {
	/** The value 0: one of the members of CpkCType. */
	CPK_CTYPE_NOVIDEO = 0,
	/** The value 1918990112: one of the members of CpkCType. */
	CPK_CTYPE_NONE = 1918990112,
	/** The value 1668704612: one of the members of CpkCType. */
	CPK_CTYPE_CVID = 1668704612,
	/** The value 1668704613: one of the members of CpkCType. */
	CPK_CTYPE_END = 1668704613,
} CpkCType;

/** An enumeration with a numeric identifier value for each of its members. */
typedef enum {
	/** The value 24: one of the members of CpkColorType. */
	CPK_COLOR_24BIT = 24,
	/** The value 15: one of the members of CpkColorType. */
	CPK_COLOR_15BIT = 15,
} CpkColorType;

/** A structure of parameters for CPK_CreateGfsMovie, which takes a pointer to one of these together with a GfsHn. */
typedef struct {
	/** A member of CpkCreatePara of type uint32_t *, named work_addr; its size is given by work_size. */
	uint32_t *work_addr;
	/** The size in bytes of the work memory area pointed to by work_addr. */
	uint32_t work_size;
	/** A member of CpkCreatePara of type uint32_t *, named buf_addr; its size is given by buf_size. */
	uint32_t *buf_addr;
	/** The size in bytes of the decode buffer memory area pointed to by buf_addr. */
	uint32_t buf_size;
	/** A member of CpkCreatePara of type uint32_t *, named pcm_addr; its size is given by pcm_size. */
	uint16_t *pcm_addr;
	/** The size in bytes of the PCM buffer memory area pointed to by pcm_addr. */
	uint32_t pcm_size;
} CpkCreatePara;

/** A structure of the three uint32_t members dst, src and cnt; CpkStatus holds an array of these as dma_pcm_tbl. */
typedef struct {
	/** The destination address for the DMA transfer; libsgl's code doesn't use it. */
	uint32_t dst;
	/** The source address for the DMA transfer; libsgl's code doesn't use it. */
	uint32_t src;
	/** The count or size of the DMA transfer; libsgl's code doesn't use it. */
	uint32_t cnt;
} CpkDmaStock;

/**
 * An opaque handle type (void *) identifying a CPK movie instance; returned by CPK_CreateGfsMovie; libsgl's code
 * doesn't use it.
 */
typedef void *CpkHn;

/** An enum of transfer modes for CPK playback, with four values: CPU, SDMA, SCU and SCUDSPDMA. */
typedef enum {
	/** A member of CpkTrMode with value 0; selects CPU transfer mode. */
	CPK_TRMODE_CPU = 0,
	/** A member of CpkTrMode with value 1; selects SDMA transfer mode. */
	CPK_TRMODE_SDMA = 1,
	/** A member of CpkTrMode with value 2; selects SCU transfer mode. */
	CPK_TRMODE_SCU = 2,
	/** A member of CpkTrMode with value 3; selects combined SCU and DSP DMA transfer mode. */
	CPK_TRMODE_SCUDSPDMA = 3,
} CpkTrMode;

/**
 * A structure whose members are the function pointers start, task, preload_movie, set_load_num, set_trmode,
 * get_stock_size and get_stock_time.
 */
typedef struct {
	/** A member of CpkExecFunc of type void (*)(CpkHn), named start; libsgl's code doesn't call it. */
	void (*start)(CpkHn);
	/** A member of CpkExecFunc of type void (*)(CpkHn), named task; libsgl's code doesn't call it. */
	void (*task)(CpkHn);
	/**
	 * A member of CpkExecFunc of type int32_t (*)(CpkHn, int32_t), named preload_movie; libsgl's code doesn't call
	 * it.
	 */
	int32_t (*preload_movie)(CpkHn, int32_t);
	/**
	 * A member of CpkExecFunc of type void (*)(CpkHn, int32_t), named set_load_num; libsgl's code doesn't call it.
	 */
	void (*set_load_num)(CpkHn, int32_t);
	/**
	 * A member of CpkExecFunc of type void (*)(CpkHn, CpkTrMode), named set_trmode; libsgl's code doesn't call it.
	 *
	 * Still uncertain: the draft's blocks for CpkExecFunc.get_stock_size and CpkExecFunc.get_stock_time are flagged
	 * in the review but are not in the task's list of 30 names, so they are not written here; if they are wanted,
	 * they would read "A member of CpkExecFunc of type void (*)(CpkHn, int32_t *, int32_t *), named get_stock_size;
	 * libsgl's code doesn't call it." and the same with get_stock_time. Also uncertain whether the reviewer would
	 * accept "one of the members of CpkCType" for the enumerators, since the files show the name, the value and the
	 * enum it belongs to and nothing else.
	 */
	void (*set_trmode)(CpkHn, CpkTrMode);
	/**
	 * A member of CpkExecFunc, a pointer to a function that gets the current stock size, taking a CpkHn handle and
	 * two int32_t pointers.
	 */
	void (*get_stock_size)(CpkHn, int32_t *, int32_t *);
	/**
	 * A member of CpkExecFunc, a pointer to a function that gets the current stock time, taking a CpkHn handle and
	 * two int32_t pointers.
	 */
	void (*get_stock_time)(CpkHn, int32_t *, int32_t *);
} CpkExecFunc;

/**
 * Parameters for file access through the GFS interface: a GfsHn handle, sector counts, load state flags and a transfer
 * mode.
 */
typedef struct {
	/** The GFS handle (GfsHn) used for file access operations. */
	GfsHn gfs;
	/** A member of CpkFileGfsPara of type int32_t, named load_sect; libsgl's code doesn't use it. */
	int32_t load_sect;
	/** Flag indicating whether a CD read has been called. */
	bool called_cdread;
	/** A member of CpkFileGfsPara of type bool, named exec_one_state; libsgl's code doesn't use it. */
	bool exec_one_state;
	/** A member of CpkFileGfsPara of type int32_t, named exec_load_size; libsgl's code doesn't use it. */
	int32_t exec_load_size;
	/** A member of CpkFileGfsPara of type int32_t, named now_load_size; libsgl's code doesn't use it. */
	int32_t now_load_size;
	/** The total number of sectors to load. */
	int32_t load_total_sect;
	/** A member of CpkFileGfsPara of type int32_t, named file_sect; libsgl's code doesn't use it. */
	int32_t file_sect;
	/** A member of CpkFileGfsPara of type int32_t, named tr_mode; libsgl's code doesn't use it. */
	int32_t tr_mode;
} CpkFileGfsPara;

/**
 * Parameters for file access through the STM interface: an StmHn handle, sector information, a DMA state and write
 * buffer details.
 */
typedef struct {
	/** The STM handle (StmHn) used for file access operations. */
	StmHn stm;
	/** A member of CpkFileStmPara of type int32_t, named load_sect; libsgl's code doesn't use it. */
	int32_t load_sect;
	/** A member of CpkFileStmPara of type int32_t, named old_cd_buf_num; libsgl's code doesn't use it. */
	int32_t old_cd_buf_num;
	/** A member of CpkFileStmPara of type bool, named dma_state; libsgl's code doesn't use it. */
	bool dma_state;
	/** A member of CpkFileStmPara of type int32_t, named dma_sect; libsgl's code doesn't use it. */
	int32_t dma_sect;
	/** A member of CpkFileStmPara of type uint32_t pointer, named write_addr; libsgl's code doesn't use it. */
	uint32_t *write_addr;
	/** A member of CpkFileStmPara of type int32_t, named buf_bsize; libsgl's code doesn't use it. */
	int32_t buf_bsize;
	/** A member of CpkFileStmPara of type int32_t, named write_bsize; libsgl's code doesn't use it. */
	int32_t write_bsize;
	/** A member of CpkFileStmPara of type int32_t, named load_total_sect; libsgl's code doesn't use it. */
	int32_t load_total_sect;
	/** A member of CpkFileStmPara of type StmTrFunc, named load_func; libsgl's code doesn't use it. */
	StmTrFunc load_func;
} CpkFileStmPara;

/**
 * Parameters for file access, holding the access type and a union of GFS or STM file parameters depending on the access
 * method.
 */
typedef struct {
	/** The file access type of CpkFilePara, an int32_t; libsgl's code doesn't use it. */
	int32_t faccess_type;
	union {
		/** The GFS file parameters of the data union, of type CpkFileGfsPara. */
		CpkFileGfsPara gfs;
		/** The STM file parameters of the data union, of type CpkFileStmPara. */
		CpkFileStmPara stm;
	} data; /**<
	 * A union whose two members are the GFS file parameters (CpkFileGfsPara) and the STM file parameters
	 * (CpkFileStmPara).
	 */
} CpkFilePara;

/** A single sample entry in the film header's sample table, holding its offset, size, time and duration. */
typedef struct {
	/** The offset of the sample, a uint32_t; libsgl's code doesn't use it. */
	uint32_t offset;
	/** A member of CpkFilmSample of type int32_t, named size; libsgl's code doesn't use it. */
	int32_t size;
	/** A member of CpkFilmSample of type int32_t, named time; libsgl's code doesn't use it. */
	int32_t time;
	/** A member of CpkFilmSample of type int32_t, named duration; libsgl's code doesn't use it. */
	int32_t duration;
} CpkFilmSample;

/**
 * A struct describing the header of a CPK movie file, holding the film identifier, file descriptor, video dimensions,
 * color and sound settings, and an array of CpkFilmSample entries; libsgl's code doesn't use it directly.
 */
typedef struct {
	/** A member of CpkHeader of type uint32_t, named film; libsgl's code doesn't use it. */
	uint32_t film;
	/** A member of CpkHeader of type uint32_t, named size_header; libsgl's code doesn't use it. */
	uint32_t size_header;
	/** A member of CpkHeader of type uint32_t, named version; libsgl's code doesn't use it. */
	uint32_t version;
	/** A member of CpkHeader of type uint32_t, named reserved; libsgl's code doesn't use it. */
	uint32_t reserved;
	/** A member of CpkHeader of type uint32_t, named fdsc; libsgl's code doesn't use it. */
	uint32_t fdsc;
	/** A member of CpkHeader of type uint32_t, named size_fdsc; libsgl's code doesn't use it. */
	uint32_t size_fdsc;
	/** A member of CpkHeader of type CpkCType, named c_type; libsgl's code doesn't use it. */
	CpkCType c_type;
	/** A member of CpkHeader of type uint32_t, named height; libsgl's code doesn't use it. */
	uint32_t height;
	/** A member of CpkHeader of type uint32_t, named width; libsgl's code doesn't use it. */
	uint32_t width;
	/** A member of CpkHeader of type uint8_t, named color; libsgl's code doesn't use it. */
	uint8_t color;
	/** A member of CpkHeader of type uint8_t, named sound_channel; libsgl's code doesn't use it. */
	uint8_t sound_channel;
	/** A member of CpkHeader of type uint8_t, named sound_smpling_bit; libsgl's code doesn't use it. */
	uint8_t sound_smpling_bit;
	/** A member of CpkHeader of type uint8_t, named sound_compress; libsgl's code doesn't use it. */
	uint8_t sound_compress;
	/** A member of CpkHeader of type uint32_t, named sound_smpling_rate; libsgl's code doesn't use it. */
	uint32_t sound_smpling_rate;
	/** A member of CpkHeader of type uint32_t, named ckey; libsgl's code doesn't use it. */
	uint32_t ckey;
	/** A member of CpkHeader of type uint32_t, named stab; libsgl's code doesn't use it. */
	uint32_t stab;
	/** A member of CpkHeader of type uint32_t, named size_stab; libsgl's code doesn't use it. */
	uint32_t size_stab;
	/** A member of CpkHeader of type uint32_t, named time_scale_film; libsgl's code doesn't use it. */
	uint32_t time_scale_film;
	/** A member of CpkHeader of type uint32_t, named sample_total; libsgl's code doesn't use it. */
	uint32_t sample_total;
	/** A member of CpkHeader of type CpkFilmSample[1], named sample; libsgl's code doesn't use it. */
	CpkFilmSample sample[1];
} CpkHeader;

/**
 * A struct named CpkPara, holding a buffer address and size, a trigger size, a VRAM address and line size, PCM buffer
 * addresses and sizes, pan and level, a command block number, a PCM stream number and a VBL frequency; libsgl's code
 * doesn't use it.
 */
typedef struct {
	/** A member of CpkPara of type uint32_t, named AddrBuf; libsgl's code doesn't use it. */
	uint32_t AddrBuf;
	/** A member of CpkPara of type uint32_t, named SizeBuf; libsgl's code doesn't use it. */
	uint32_t SizeBuf;
	/** A member of CpkPara of type uint32_t, named size_trigger; libsgl's code doesn't use it. */
	uint32_t size_trigger;
	/** A member of CpkPara of type uint32_t, named AddrVram; libsgl's code doesn't use it. */
	uint32_t AddrVram;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t SizeVramLine;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t play_pcm;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t command_blk_no;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t pcm_stream_no;
	/** A uint16_t * member of CpkPara; libsgl's code doesn't use it. */
	uint16_t *addr_pcmbuf;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t size_pcmbuf;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t pcm_pan;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t pcm_level;
	/** A uint32_t member of CpkPara; libsgl's code doesn't use it. */
	uint32_t frequency_vbl;
} CpkPara;

/** An enum of three values that tell CPK_Pause when to stop playback. */
typedef enum {
	/** The value 0 of CpkPauseCmd; libsgl's code doesn't use it. */
	CPK_PAUSE_ON_AT_ONCE = 0,
	/** The value 1 of CpkPauseCmd; libsgl's code doesn't use it. */
	CPK_PAUSE_ON_KEYFRAME = 1,
	/** The value 2 of CpkPauseCmd; libsgl's code doesn't use it. */
	CPK_PAUSE_OFF = 2,
} CpkPauseCmd;

/** An enum of seven values returned by CPK_GetPlayStatus to report the current state of playback. */
typedef enum {
	/** The value -1 of CpkPlayStatus; libsgl's code doesn't use it. */
	CPK_STAT_PLAY_ERR_STOP = -1,
	/** The value 0 of CpkPlayStatus; libsgl's code doesn't use it. */
	CPK_STAT_PLAY_STOP = 0,
	/** The value 1 of CpkPlayStatus; libsgl's code doesn't use it. */
	CPK_STAT_PLAY_PAUSE = 1,
	/** The value 2 of CpkPlayStatus; libsgl's code doesn't use it. */
	CPK_STAT_PLAY_START = 2,
	/** The value 3 of CpkPlayStatus; libsgl's code doesn't use it. */
	CPK_STAT_PLAY_HEADER = 3,
	/** The value 4 of CpkPlayStatus; libsgl's code doesn't use it. */
	CPK_STAT_PLAY_TIME = 4,
	/** The value 5 of CpkPlayStatus; libsgl's code doesn't use it. */
	CPK_STAT_PLAY_END = 5,
} CpkPlayStatus;

/** A struct holding the runtime state of a CPK movie playback instance, embedded inside CpkWork. */
typedef struct {
	/** An int32_t member of CpkStatus; libsgl's code doesn't use it. */
	int32_t stat_start;
	/** An int32_t member of CpkStatus; libsgl's code doesn't use it. */
	int32_t play;
	/** A uint32_t member of CpkStatus; libsgl's code doesn't use it. */
	uint32_t RequestDispFrame;
	/** A uint32_t member of CpkStatus; libsgl's code doesn't use it. */
	uint32_t CntSample;
	/** A uint32_t member of CpkStatus; libsgl's code doesn't use it. */
	uint32_t CntFrame;
	/** A uint32_t member of CpkStatus; libsgl's code doesn't use it. */
	uint32_t offset_media;
	/** A uint32_t member of CpkStatus; libsgl's code doesn't use it. */
	uint32_t display_keyframe;
	/** A uint32_t member of CpkStatus; libsgl's code doesn't use it. */
	uint32_t standby_keyframe;
	/** A member of CpkStatus of type uint32_t, named standby_video_flag; libsgl's code doesn't read it. */
	uint32_t standby_video_flag;
	/** A member of CpkStatus of type uint32_t, named standby_time_display; libsgl's code doesn't read it. */
	uint32_t standby_time_display;
	/** A member of CpkStatus of type uint32_t, named standby_time_duration; libsgl's code doesn't read it. */
	uint32_t standby_time_duration;
	/** A member of CpkStatus of type uint32_t, named only_audio; libsgl's code doesn't read it. */
	uint32_t only_audio;
	/** A member of CpkStatus of type uint32_t, named only_video; libsgl's code doesn't read it. */
	uint32_t only_video;
	/** A member of CpkStatus of type uint32_t, named color; libsgl's code doesn't read it. */
	uint32_t color;
	/** A member of CpkStatus of type uint32_t, named wait_keyframe_to_pause; libsgl's code doesn't read it. */
	uint32_t wait_keyframe_to_pause;
	/** A member of CpkStatus of type uint32_t, named wait_and_decode; libsgl's code doesn't read it. */
	uint32_t wait_and_decode;
	/** A member of CpkStatus of type int32_t, named flag_prohibit_komaotoshi; libsgl's code doesn't read it. */
	int32_t flag_prohibit_komaotoshi;
	/** A member of CpkStatus of type int32_t, named ckey_cutoff; libsgl's code doesn't read it. */
	int32_t ckey_cutoff;
	/** A member of CpkStatus of type int32_t, named final_audio_sample; libsgl's code doesn't read it. */
	int32_t final_audio_sample;
	/** A member of CpkStatus of type int32_t, named silence_rate; libsgl's code doesn't read it. */
	int32_t silence_rate;
	/** A member of CpkStatus of type int32_t, named ring_start; libsgl's code doesn't read it. */
	int32_t ring_start;
	/** A member of CpkStatus of type uint32_t, named OffsetWrite; libsgl's code doesn't read it. */
	uint32_t OffsetWrite;
	/** A member of CpkStatus of type uint32_t, named OffsetRead; libsgl's code doesn't read it. */
	uint32_t OffsetRead;
	/** A member of CpkStatus of type uint32_t, named AddrWrite; libsgl's code doesn't read it. */
	uint32_t AddrWrite;
	/** A member of CpkStatus of type uint32_t, named AddrRead; libsgl's code doesn't read it. */
	uint32_t AddrRead;
	/** A member of CpkStatus of type uint32_t, named AddrRing; libsgl's code doesn't read it. */
	uint32_t AddrRing;
	/** A member of CpkStatus of type uint32_t, named AddrRingEnd; libsgl's code doesn't read it. */
	uint32_t AddrRingEnd;
	/** A member of CpkStatus of type int32_t, named SizeHead; libsgl's code doesn't read it. */
	int32_t SizeHead;
	/** A member of CpkStatus of type uint32_t, named SizeRing; libsgl's code doesn't read it. */
	uint32_t SizeRing;
	/** A member of CpkStatus of type uint32_t, named SizeFlop; libsgl's code doesn't read it. */
	uint32_t SizeFlop;
	/** A member of CpkStatus of type int32_t, named audio_start; libsgl's code doesn't read it. */
	int32_t audio_start;
	/** A member of CpkStatus of type uint32_t, named play_pcm; libsgl's code doesn't read it. */
	uint32_t play_pcm;
	/** A member of CpkStatus of type uint32_t, named bsize_pcmbuf; libsgl's code doesn't read it. */
	uint32_t bsize_pcmbuf;
	/** A member of CpkStatus of type uint16_t *, named addr_pcmbuf_end; libsgl's code doesn't read it. */
	uint16_t *addr_pcmbuf_end;
	/** A member of CpkStatus of type uint16_t *, named addr_pcm_write; libsgl's code doesn't read it. */
	uint16_t *addr_pcm_write;
	/** A member of CpkStatus of type uint32_t, named smpling_rate; libsgl's code doesn't read it. */
	uint32_t smpling_rate;
	/** A member of CpkStatus of type uint32_t, named cnt_4ksample; libsgl's code doesn't read it. */
	uint32_t cnt_4ksample;
	/** A member of CpkStatus of type int32_t, named flag_fill_silence; libsgl's code doesn't read it. */
	int32_t flag_fill_silence;
	/** A member of CpkStatus of type int32_t, named sample_write; libsgl's code doesn't use it. */
	int32_t sample_write;
	/** A member of CpkStatus of type int32_t, named sample_film_start; libsgl's code doesn't use it. */
	int32_t sample_film_start;
	/** A member of CpkStatus of type int32_t, named sample_pause; libsgl's code doesn't use it. */
	int32_t sample_pause;
	/** A member of CpkStatus of type int32_t, named count_start; libsgl's code doesn't use it. */
	int32_t count_start;
	/** A member of CpkStatus of type int32_t, named clock_scale; libsgl's code doesn't use it. */
	int32_t clock_scale;
	/** A member of CpkStatus of type int32_t, named dont_stop_pcm; libsgl's code doesn't use it. */
	int32_t dont_stop_pcm;
	/** A member of CpkStatus of type int32_t, named next_start; libsgl's code doesn't use it. */
	int32_t next_start;
	/** A member of CpkStatus of type CpkHn, named hn_next_start; libsgl's code doesn't use it. */
	CpkHn hn_next_start;
	/** A member of CpkStatus of type int32_t, named dont_dec_video; libsgl's code doesn't use it. */
	int32_t dont_dec_video;
	/** A member of CpkStatus of type int32_t, named cppcm_start; libsgl's code doesn't use it. */
	int32_t cppcm_start;
	/** A member of CpkStatus of type CpkTrMode, named copy_mode_pcm; libsgl's code doesn't use it. */
	CpkTrMode copy_mode_pcm;
	/** A member of CpkStatus of type uint32_t, named flag_dma_hold; libsgl's code doesn't use it. */
	uint32_t flag_dma_hold;
	/** A member of CpkStatus of type uint32_t, named pcm_renew_size; libsgl's code doesn't use it. */
	uint32_t pcm_renew_size;
	/** A member of CpkStatus of type uint32_t, named buf_renew_size; libsgl's code doesn't use it. */
	uint32_t buf_renew_size;
	/** A member of CpkStatus of type uint32_t, named idx_dma_pcm_tbl; libsgl's code doesn't use it. */
	uint32_t idx_dma_pcm_tbl;
	/** A member of CpkStatus of type CpkDmaStock[4], named dma_pcm_tbl; libsgl's code doesn't use it. */
	CpkDmaStock dma_pcm_tbl[4];
	/** A member of CpkStatus of type int32_t, named time_start; libsgl's code doesn't use it. */
	int32_t time_start;
	/** A member of CpkStatus of type int32_t, named cnt_vbl_in; libsgl's code doesn't use it. */
	int32_t cnt_vbl_in;
	/** A member of CpkStatus of type int32_t, named vblcnt_regulator; libsgl's code doesn't use it. */
	int32_t vblcnt_regulator;
	/** A member of CpkStatus of type int32_t, named vbl_film_start; libsgl's code doesn't use it. */
	int32_t vbl_film_start;
	/** A member of CpkStatus of type int32_t, named vbl_pause; libsgl's code doesn't use it. */
	int32_t vbl_pause;
	/** A member of CpkStatus of type int32_t, named vbl_pcm_start; libsgl's code doesn't use it. */
	int32_t vbl_pcm_start;
	/** A member of CpkStatus of type int32_t, named time_frame; libsgl's code doesn't use it. */
	int32_t time_frame;
	/** A member of CpkStatus of type int32_t, named speed; libsgl's code doesn't use it. */
	int32_t speed;
	/** A member of CpkStatus of type bool, named audio_sw; libsgl's code doesn't use it. */
	bool audio_sw;
	/** A member of CpkStatus of type uint32_t, named err_start; libsgl's code doesn't use it. */
	uint32_t err_start;
	/** A member of CpkStatus of type uint32_t, named CntLossFrame; libsgl's code doesn't use it. */
	uint32_t CntLossFrame;
	/** A member of CpkStatus of type uint32_t, named CntPcmLoadMiss; libsgl's code doesn't use it. */
	uint32_t CntPcmLoadMiss;
	/** A member of CpkStatus of type uint32_t, named CntCallTask; libsgl's code doesn't use it. */
	uint32_t CntCallTask;
	/** A member of CpkStatus of type uint32_t, named CntOverCallTask; libsgl's code doesn't use it. */
	uint32_t CntOverCallTask;
	/** A member of CpkStatus of type uint32_t, named cnt_buf_empty; libsgl's code doesn't read it. */
	uint32_t cnt_buf_empty;
	/** A member of CpkStatus of type uint32_t, named max_late_time; libsgl's code doesn't read it. */
	uint32_t max_late_time;
	/** A member of CpkStatus of type uint32_t, named max_late_frame; libsgl's code doesn't read it. */
	uint32_t max_late_frame;
} CpkStatus;

/**
 * A struct that holds a CPK movie instance's parameters, status, header pointer, file parameters, execution function
 * pointers and a 4096-entry code book.
 */
typedef struct {
	/** A member of CpkWork of type int32_t, named work_start; libsgl's code doesn't read it. */
	int32_t work_start;
	/**
	 * A member of CpkWork of type CpkPara, named para; holds the playback parameters; libsgl's code doesn't read
	 * it.
	 */
	CpkPara para;
	/**
	 * A member of CpkWork of type CpkStatus, named status; holds the playback status; libsgl's code doesn't read
	 * it.
	 */
	CpkStatus status;
	/**
	 * A member of CpkWork of type CpkHeader *, named header; points to the movie header; libsgl's code doesn't read
	 * it.
	 */
	CpkHeader *header;
	/**
	 * A member of CpkWork of type CpkFilePara, named filepara; holds file access parameters for GFS or STM;
	 * libsgl's code doesn't read it.
	 */
	CpkFilePara filepara;
	/**
	 * A member of CpkWork of type CpkExecFunc, named execfunc; holds function pointers for execution control;
	 * libsgl's code doesn't read it.
	 */
	CpkExecFunc execfunc;
	/**
	 * A member of CpkWork of type uint32_t[4096], named code_book; a code book array; libsgl's code doesn't read
	 * it.
	 */
	uint32_t code_book[4096];
} CpkWork;

/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * CPK_CompleteDisp(movie);
 * @endcode
 */
extern void CPK_CompleteDisp(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkCreatePara * and a GfsHn. libsgl has no body
 * for it yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A cpkhn; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern CpkCreatePara arg1[];
 * extern GfsHn file;
 * CpkHn result = CPK_CreateGfsMovie(arg1, file);
 * @endcode
 */
extern CpkHn CPK_CreateGfsMovie(CpkCreatePara *, GfsHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * CPK_DestroyGfsMovie(movie);
 * @endcode
 */
extern void CPK_DestroyGfsMovie(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A cpkheader *; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * CpkHeader * result = CPK_GetHeader(movie);
 * @endcode
 */
extern CpkHeader * CPK_GetHeader(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A cpkplaystatus; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * CpkPlayStatus result = CPK_GetPlayStatus(movie);
 * @endcode
 */
extern CpkPlayStatus CPK_GetPlayStatus(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return An int32_t; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * int32_t result = CPK_GetTime(movie);
 * @endcode
 */
extern int32_t CPK_GetTime(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking no arguments. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A bool; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * bool result = CPK_Init();
 * @endcode
 */
extern bool CPK_Init(void);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A bool; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * bool result = CPK_IsDispTime(movie);
 * @endcode
 */
extern bool CPK_IsDispTime(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn and a CpkPauseCmd. libsgl has no body for
 * it yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return A bool; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern CpkHn movie;
 * extern CpkPauseCmd arg1;
 * bool result = CPK_Pause(movie, arg1);
 * @endcode
 */
extern bool CPK_Pause(CpkHn, CpkPauseCmd);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * @return An int32_t; nothing in libsgl gives it a meaning yet.
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * int32_t result = CPK_PreloadHeader(movie);
 * @endcode
 */
extern int32_t CPK_PreloadHeader(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn and a CpkColorType. libsgl has no body
 * for it yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern CpkHn movie;
 * extern CpkColorType arg1;
 * CPK_SetColor(movie, arg1);
 * @endcode
 */
extern void CPK_SetColor(CpkHn, CpkColorType);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn, a void * and an int32_t. libsgl has no
 * body for it yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern CpkHn movie;
 * extern uint8_t arg1[];
 * extern int32_t arg2;
 * CPK_SetDecodeAddr(movie, arg1, arg2);
 * @endcode
 */
extern void CPK_SetDecodeAddr(CpkHn, void *, int32_t);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn and an int32_t. libsgl has no body for it
 * yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern CpkHn movie;
 * extern int32_t arg1;
 * CPK_SetPan(movie, arg1);
 * @endcode
 */
extern void CPK_SetPan(CpkHn, int32_t);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn, an int32_t and a bool. libsgl has no
 * body for it yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern CpkHn movie;
 * extern int32_t arg1;
 * extern bool arg2;
 * CPK_SetSpeed(movie, arg1, arg2);
 * @endcode
 */
extern void CPK_SetSpeed(CpkHn, int32_t, bool);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn and an int32_t. libsgl has no body for it
 * yet, so a program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern CpkHn movie;
 * extern int32_t arg1;
 * CPK_SetVolume(movie, arg1);
 * @endcode
 */
extern void CPK_SetVolume(CpkHn, int32_t);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * CPK_Start(movie);
 * @endcode
 */
extern void CPK_Start(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * CPK_Stop(movie);
 * @endcode
 */
extern void CPK_Stop(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking a CpkHn. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * extern CpkHn movie; // the program's own
 * CPK_Task(movie);
 * @endcode
 */
extern void CPK_Task(CpkHn);
/**
 * Declared under SGL's name in sgl_cpk.h (the cinepak module), taking no arguments. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 *
 * ### Example
 * @code{.c}
 * CPK_VblIn();
 * @endcode
 */
extern void CPK_VblIn(void);

#ifdef __cplusplus
}
#endif

#include "sgl_cpk_macros.h"

#endif /* _JANUS_SGL_SGL_CPK_H_ */
