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
#define CPK_15WORK_BSIZE 0x21CCU
#define CPK_15WORK_DSIZE 0x873U
#define CPK_24WORK_BSIZE 0x41CCU
#define CPK_24WORK_DSIZE 0x1073U
#define CPK_BSIZE_CODE1BOOK 0x800

typedef enum {
	CPK_CTYPE_NOVIDEO = 0,
	CPK_CTYPE_NONE = 1918990112,
	CPK_CTYPE_CVID = 1668704612,
	CPK_CTYPE_END = 1668704613,
} CpkCType;

typedef enum {
	CPK_COLOR_24BIT = 24,
	CPK_COLOR_15BIT = 15,
} CpkColorType;

typedef struct {
	uint32_t *work_addr;
	uint32_t work_size;
	uint32_t *buf_addr;
	uint32_t buf_size;
	uint16_t *pcm_addr;
	uint32_t pcm_size;
} CpkCreatePara;

typedef struct {
	uint32_t dst;
	uint32_t src;
	uint32_t cnt;
} CpkDmaStock;

typedef void *CpkHn;

typedef enum {
	CPK_TRMODE_CPU = 0,
	CPK_TRMODE_SDMA = 1,
	CPK_TRMODE_SCU = 2,
	CPK_TRMODE_SCUDSPDMA = 3,
} CpkTrMode;

typedef struct {
	void (*start)(CpkHn);
	void (*task)(CpkHn);
	int32_t (*preload_movie)(CpkHn, int32_t);
	void (*set_load_num)(CpkHn, int32_t);
	void (*set_trmode)(CpkHn, CpkTrMode);
	void (*get_stock_size)(CpkHn, int32_t *, int32_t *);
	void (*get_stock_time)(CpkHn, int32_t *, int32_t *);
} CpkExecFunc;

typedef struct {
	GfsHn gfs;
	int32_t load_sect;
	bool called_cdread;
	bool exec_one_state;
	int32_t exec_load_size;
	int32_t now_load_size;
	int32_t load_total_sect;
	int32_t file_sect;
	int32_t tr_mode;
} CpkFileGfsPara;

typedef struct {
	StmHn stm;
	int32_t load_sect;
	int32_t old_cd_buf_num;
	bool dma_state;
	int32_t dma_sect;
	uint32_t *write_addr;
	int32_t buf_bsize;
	int32_t write_bsize;
	int32_t load_total_sect;
	StmTrFunc load_func;
} CpkFileStmPara;

typedef struct {
	int32_t faccess_type;
	union {
		CpkFileGfsPara gfs;
		CpkFileStmPara stm;
	} data;
} CpkFilePara;

typedef struct {
	uint32_t offset;
	int32_t size;
	int32_t time;
	int32_t duration;
} CpkFilmSample;

typedef struct {
	uint32_t film;
	uint32_t size_header;
	uint32_t version;
	uint32_t reserved;
	uint32_t fdsc;
	uint32_t size_fdsc;
	CpkCType c_type;
	uint32_t height;
	uint32_t width;
	uint8_t color;
	uint8_t sound_channel;
	uint8_t sound_smpling_bit;
	uint8_t sound_compress;
	uint32_t sound_smpling_rate;
	uint32_t ckey;
	uint32_t stab;
	uint32_t size_stab;
	uint32_t time_scale_film;
	uint32_t sample_total;
	CpkFilmSample sample[1];
} CpkHeader;

typedef struct {
	uint32_t AddrBuf;
	uint32_t SizeBuf;
	uint32_t size_trigger;
	uint32_t AddrVram;
	uint32_t SizeVramLine;
	uint32_t play_pcm;
	uint32_t command_blk_no;
	uint32_t pcm_stream_no;
	uint16_t *addr_pcmbuf;
	uint32_t size_pcmbuf;
	uint32_t pcm_pan;
	uint32_t pcm_level;
	uint32_t frequency_vbl;
} CpkPara;

typedef enum {
	CPK_PAUSE_ON_AT_ONCE = 0,
	CPK_PAUSE_ON_KEYFRAME = 1,
	CPK_PAUSE_OFF = 2,
} CpkPauseCmd;

typedef enum {
	CPK_STAT_PLAY_ERR_STOP = -1,
	CPK_STAT_PLAY_STOP = 0,
	CPK_STAT_PLAY_PAUSE = 1,
	CPK_STAT_PLAY_START = 2,
	CPK_STAT_PLAY_HEADER = 3,
	CPK_STAT_PLAY_TIME = 4,
	CPK_STAT_PLAY_END = 5,
} CpkPlayStatus;

typedef struct {
	int32_t stat_start;
	int32_t play;
	uint32_t RequestDispFrame;
	uint32_t CntSample;
	uint32_t CntFrame;
	uint32_t offset_media;
	uint32_t display_keyframe;
	uint32_t standby_keyframe;
	uint32_t standby_video_flag;
	uint32_t standby_time_display;
	uint32_t standby_time_duration;
	uint32_t only_audio;
	uint32_t only_video;
	uint32_t color;
	uint32_t wait_keyframe_to_pause;
	uint32_t wait_and_decode;
	int32_t flag_prohibit_komaotoshi;
	int32_t ckey_cutoff;
	int32_t final_audio_sample;
	int32_t silence_rate;
	int32_t ring_start;
	uint32_t OffsetWrite;
	uint32_t OffsetRead;
	uint32_t AddrWrite;
	uint32_t AddrRead;
	uint32_t AddrRing;
	uint32_t AddrRingEnd;
	int32_t SizeHead;
	uint32_t SizeRing;
	uint32_t SizeFlop;
	int32_t audio_start;
	uint32_t play_pcm;
	uint32_t bsize_pcmbuf;
	uint16_t *addr_pcmbuf_end;
	uint16_t *addr_pcm_write;
	uint32_t smpling_rate;
	uint32_t cnt_4ksample;
	int32_t flag_fill_silence;
	int32_t sample_write;
	int32_t sample_film_start;
	int32_t sample_pause;
	int32_t count_start;
	int32_t clock_scale;
	int32_t dont_stop_pcm;
	int32_t next_start;
	CpkHn hn_next_start;
	int32_t dont_dec_video;
	int32_t cppcm_start;
	CpkTrMode copy_mode_pcm;
	uint32_t flag_dma_hold;
	uint32_t pcm_renew_size;
	uint32_t buf_renew_size;
	uint32_t idx_dma_pcm_tbl;
	CpkDmaStock dma_pcm_tbl[4];
	int32_t time_start;
	int32_t cnt_vbl_in;
	int32_t vblcnt_regulator;
	int32_t vbl_film_start;
	int32_t vbl_pause;
	int32_t vbl_pcm_start;
	int32_t time_frame;
	int32_t speed;
	bool audio_sw;
	uint32_t err_start;
	uint32_t CntLossFrame;
	uint32_t CntPcmLoadMiss;
	uint32_t CntCallTask;
	uint32_t CntOverCallTask;
	uint32_t cnt_buf_empty;
	uint32_t max_late_time;
	uint32_t max_late_frame;
} CpkStatus;

typedef struct {
	int32_t work_start;
	CpkPara para;
	CpkStatus status;
	CpkHeader *header;
	CpkFilePara filepara;
	CpkExecFunc execfunc;
	uint32_t code_book[4096];
} CpkWork;

extern void CPK_CompleteDisp(CpkHn);
extern CpkHn CPK_CreateGfsMovie(CpkCreatePara *, GfsHn);
extern void CPK_DestroyGfsMovie(CpkHn);
extern CpkHeader * CPK_GetHeader(CpkHn);
extern CpkPlayStatus CPK_GetPlayStatus(CpkHn);
extern int32_t CPK_GetTime(CpkHn);
extern bool CPK_Init(void);
extern bool CPK_IsDispTime(CpkHn);
extern bool CPK_Pause(CpkHn, CpkPauseCmd);
extern int32_t CPK_PreloadHeader(CpkHn);
extern void CPK_SetColor(CpkHn, CpkColorType);
extern void CPK_SetDecodeAddr(CpkHn, void *, int32_t);
extern void CPK_SetPan(CpkHn, int32_t);
extern void CPK_SetSpeed(CpkHn, int32_t, bool);
extern void CPK_SetVolume(CpkHn, int32_t);
extern void CPK_Start(CpkHn);
extern void CPK_Stop(CpkHn);
extern void CPK_Task(CpkHn);
extern void CPK_VblIn(void);

#ifdef __cplusplus
}
#endif

#include "sgl_cpk_macros.h"

#endif /* _JANUS_SGL_SGL_CPK_H_ */
