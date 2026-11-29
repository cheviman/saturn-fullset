/**
 *    Name:         sega_gfs.h
 *    Description:  SGL's header of this name, the 71 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

#ifndef _JANUS_SGL_SEGA_GFS_H_
#define _JANUS_SGL_SEGA_GFS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sega_cdc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
#define GFS_ERR_ALIGN (-21)
#define GFS_ERR_BFUL (-24)
#define GFS_ERR_BUSY (-18)
#define GFS_ERR_CDBFS (-7)
#define GFS_ERR_CDNODISC (-2)
#define GFS_ERR_CDOPEN (-23)
#define GFS_ERR_CDRD (-1)
#define GFS_ERR_CDROM (-3)
#define GFS_ERR_DIR (-6)
#define GFS_ERR_DIRTBL (-4)
#define GFS_ERR_FATAL (-25)
#define GFS_ERR_FBUSY (-16)
#define GFS_ERR_FID (-10)
#define GFS_ERR_HNDL (-11)
#define GFS_ERR_NEXIST (-9)
#define GFS_ERR_NOHNDL (-19)
#define GFS_ERR_NONAME (-8)
#define GFS_ERR_NUM (-14)
#define GFS_ERR_OFS (-15)
#define GFS_ERR_OK 0
#define GFS_ERR_OPENMAX (-5)
#define GFS_ERR_ORG (-13)
#define GFS_ERR_PARA (-17)
#define GFS_ERR_PUINUSE (-20)
#define GFS_ERR_SEEK (-12)
#define GFS_ERR_TMOUT (-22)

typedef struct {
	int32_t flt;
	int32_t buf;
	int32_t flnout;
} GfcdFconQu;

typedef struct {
	uint8_t flt;
	uint8_t fmode;
	CdcSubh subh;
	int32_t fad;
	int32_t snum;
} GfcdSelQu;

typedef struct {
	void *data;
	int32_t adlt;
	int32_t len;
	int32_t nsct;
	bool use;
} GfsDataPack;

typedef GfsDataPack *GfdpHn;

typedef struct {
	int32_t bufno;
	int32_t sctsz;
	int32_t flt;
	CdcSubh subh;
	int32_t fmode;
	int32_t puid;
	int32_t filepos;
	int32_t sctpos;
	int32_t sfad;
	int32_t efad;
} GfsCdRsrc;

typedef struct {
	int8_t use_buf[24];
	int8_t use_filt[24];
	bool use_pu;
	int32_t tr_bufno;
	int32_t puid;
	int32_t timer;
	CdcStat stat;
	void (*func)(void *);
	void *obj;
	struct {
		int32_t len;
		int32_t stat;
		GfcdSelQu selq[24];
	} tsk_setflt;
	struct {
		int32_t len;
		int32_t stat;
		GfcdFconQu fconq[24];
	} tsk_fltcon;
	struct {
		int32_t stat;
		int32_t flt;
	} tsk_setcon;
	struct {
		int32_t stat;
		int32_t bufno;
		int32_t spos;
		int32_t usct;
		int32_t cnt;
		int32_t *nsct;
		int32_t *nbyte;
	} tsk_getlen;
	struct {
		int32_t stat;
		int32_t bufno;
		int32_t sctpos;
		int32_t nsct;
	} tsk_reqdat;
	struct {
		int32_t stat;
		int32_t bufno;
		int32_t sctpos;
		int32_t nsct;
	} tsk_delsct;
	struct {
		int32_t stat;
		int32_t dst;
		int32_t src;
		int32_t spos;
		int32_t snum;
		int32_t fmode;
	} tsk_movsct;
	struct {
		int32_t stat;
		int16_t fid;
		int16_t work;
		int32_t *ndir;
	} tsk_chgdir;
} GfsCdbMng;

typedef struct {
	CdcFile dirrec;
} GfsDirId;

typedef struct {
	CdcFile dirrec;
	int8_t fname[12];
} GfsDirName;

typedef struct {
	int32_t type;
	int32_t ndir;
	union {
		GfsDirId *dir_i;
		GfsDirName *dir_n;
	} dir;
} GfsDirTbl;

typedef struct {
	GfsDirTbl dirtbl;
	int32_t nfile;
} GfsDirMng;

typedef struct {
	void *data;
	int32_t filepos;
	int32_t sctpos;
	int32_t sctnum;
} GfsMemRsrc;

typedef struct {
	int32_t fid;
	int32_t filepos;
	int32_t sctpos;
	int32_t sctnum;
} GfsScsiRsrc;

typedef struct {
	int32_t ftype;
	union {
		GfsCdRsrc cd;
		GfsScsiRsrc scsi;
		GfsMemRsrc mem;
	} rsrc;
} GfsDtsrc;

typedef void (*GfsErrFunc)(void *, int32_t);

typedef struct {
	GfsErrFunc func;
	void *obj;
	int32_t code;
} GfsErrStat;

typedef struct {
	int32_t fid;
	CdcFile finfo;
	int32_t sctsz;
	int32_t nsct;
	int32_t lstrm;
} GfsFinfo;

typedef struct {
	GfsFinfo finfo;
	GfsDtsrc dtsrc;
	int32_t gmode;
	int32_t stat;
	int32_t sct;
	int32_t sctcnt;
	int32_t sctmax;
} GfsFlow;

typedef int32_t (*GfsTransFunc)(void *, int32_t);

typedef struct {
	void *buf;
	int32_t size;
	int32_t wp;
	GfdpHn dps;
	GfdpHn dpd;
	int32_t tsctmax;
	int32_t tsct;
	int32_t tsctcnt;
	int32_t tbytcnt;
	void *obj;
	GfsTransFunc tfunc;
	int32_t unit;
	bool active;
	int32_t stat;
	int32_t mode;
} GfsTrans;

typedef struct {
	bool used;
	int32_t amode;
	int32_t astat;
	GfsFlow flow;
	GfsTrans trans;
} GfsFile;

typedef struct {
	int32_t (*flowin)(GfsFlow *);
	void (*stopin)(GfsFlow *, bool);
	int32_t (*seek)(GfsFlow *, int32_t);
	int32_t (*tell)(GfsFlow *);
} GfsFileFunc;

typedef GfsFile *GfsHn;

typedef struct {
	GfsHn access_file[24];
	int32_t nfile;
} GfsSvr;

typedef struct {
	int32_t openmax;
	GfsFileFunc functbl[3];
	GfsSvr svr;
	GfsDirMng curdir;
	GfsHn pickup;
	int32_t sfad;
	int32_t efad;
	GfsHn trans;
	GfsErrStat error;
	uint32_t flags;
	int32_t timer;
	GfsCdbMng cdb;
	GfsDataPack srcpk;
	GfsDataPack dstpk;
	uint8_t sect_buf[2048];
	GfsFile file[1];
} GfsMng;

enum GfsDirType {
	GFS_DIR_ID = 0,
	GFS_DIR_NAME = 1,
};

enum GfsSeekMode {
	GFS_SEEK_SET = 0,
	GFS_SEEK_CUR = 1,
	GFS_SEEK_END = 2,
};

extern int32_t GFS_ByteToSct(GfsHn, int32_t);
extern void GFS_Close(GfsHn);
extern int32_t GFS_Fread(GfsHn, int32_t, void *, int32_t);
extern int32_t GFS_GetDirInfo(int32_t, GfsDirId *);
extern void GFS_GetFileInfo(GfsHn, int32_t *, int32_t *, int32_t *, int32_t *);
extern void GFS_GetFileSize(GfsHn, int32_t *, int32_t *, int32_t *);
extern int32_t GFS_Init(int32_t, void *, GfsDirTbl *);
extern bool GFS_IsEof(GfsHn);
extern int32_t GFS_Load(int32_t, int32_t, void *, int32_t);
extern int32_t GFS_LoadDir(int32_t, GfsDirTbl *);
extern int32_t GFS_NameToId(int8_t *);
extern GfsHn GFS_Open(int32_t);
extern int32_t GFS_Seek(GfsHn, int32_t, int32_t);
extern int32_t GFS_SetDir(GfsDirTbl *);
extern int32_t GFS_Tell(GfsHn);

#ifdef __cplusplus
}
#endif

#include "sega_gfs_macros.h"

#endif /* _JANUS_SGL_SEGA_GFS_H_ */
