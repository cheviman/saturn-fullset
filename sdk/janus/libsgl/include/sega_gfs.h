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

/**
 * @file
 * @brief SGL's header of this name, the 71 names of it interface.json gives.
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
/** The value -21: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_ALIGN (-21)
/** The value -24: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_BFUL (-24)
/** The value -18: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_BUSY (-18)
/** The value -7: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_CDBFS (-7)
/** The value -2: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_CDNODISC (-2)
/** The value -23: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_CDOPEN (-23)
/** The value -1: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_CDRD (-1)
/** The value -3: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_CDROM (-3)
/** The value -6: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_DIR (-6)
/** The value -4: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_DIRTBL (-4)
/** The value -25: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_FATAL (-25)
/** The value -16: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_FBUSY (-16)
/** The value -10: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_FID (-10)
/** The value -11: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_HNDL (-11)
/** The value -9: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_NEXIST (-9)
/** The value -19: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_NOHNDL (-19)
/** The value -8: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_NONAME (-8)
/** The value -14: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_NUM (-14)
/** The value -15: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_OFS (-15)
/** The value 0: the GFS success code; libsgl's code doesn't use it. */
#define GFS_ERR_OK 0
/** The value -5: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_OPENMAX (-5)
/** The value -13: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_ORG (-13)
/** The value -17: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_PARA (-17)
/** The value -20: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_PUINUSE (-20)
/** The value -12: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_SEEK (-12)
/** The value -22: a GFS error code; libsgl's code doesn't use it. */
#define GFS_ERR_TMOUT (-22)

/** A structure with three int32_t members; libsgl's code doesn't use it. */
typedef struct {
	/** A member of GfcdFconQu of type int32_t, named flt; libsgl's code doesn't use it. */
	int32_t flt;
	/** A member of GfcdFconQu of type int32_t, named buf; libsgl's code doesn't use it. */
	int32_t buf;
	/** A member of GfcdFconQu of type int32_t, named flnout; libsgl's code doesn't use it. */
	int32_t flnout;
} GfcdFconQu;

/**
 * A struct with five members describing a CD sector selection: a filter, a file mode, a subheader, an address and a
 * sector number. libsgl's code doesn't use it.
 */
typedef struct {
	/** A member of GfcdSelQu of type uint8_t, named flt; libsgl's code doesn't read it. */
	uint8_t flt;
	/** A member of GfcdSelQu of type uint8_t, named fmode; libsgl's code doesn't read it. */
	uint8_t fmode;
	/** A member of GfcdSelQu of type CdcSubh, named subh; libsgl's code doesn't read it. */
	CdcSubh subh;
	/** A member of GfcdSelQu of type int32_t, named fad; libsgl's code doesn't read it. */
	int32_t fad;
	/** A member of GfcdSelQu of type int32_t, named snum; libsgl's code doesn't read it. */
	int32_t snum;
} GfcdSelQu;

/**
 * A struct of five members: a data pointer, an adlt, a len, an nsct and a use flag. GfsMng holds two instances, srcpk
 * and dstpk.
 */
typedef struct {
	/**
	 * A member of GfsDataPack of type void pointer, named data; libsgl's code names it in polygon.c at lines 201
	 * and 293, where it reads and writes a PDATA pointer.
	 */
	void *data;
	/** A member of GfsDataPack of type int32_t, named adlt; libsgl's code doesn't read it. */
	int32_t adlt;
	/** A member of GfsDataPack of type int32_t, named len; libsgl's code doesn't read it. */
	int32_t len;
	/** A member of GfsDataPack of type int32_t, named nsct; libsgl's code doesn't read it. */
	int32_t nsct;
	/** A member of GfsDataPack of type bool, named use; libsgl's code doesn't read it. */
	bool use;
} GfsDataPack;

/** A typedef for a pointer to GfsDataPack; libsgl's code doesn't use it. */
typedef GfsDataPack *GfdpHn;

/**
 * A struct with ten members describing a CD resource: buffer number, sector size, filter, subheader, file mode, pickup
 * unit id, file position, sector position and a start and end address. libsgl's code doesn't use it.
 */
typedef struct {
	/** A member of GfsCdRsrc of type int32_t, named bufno; libsgl's code doesn't read it. */
	int32_t bufno;
	/** A member of GfsCdRsrc of type int32_t, named sctsz; libsgl's code doesn't read it. */
	int32_t sctsz;
	/** A member of GfsCdRsrc of type int32_t, named flt; libsgl's code doesn't read it. */
	int32_t flt;
	/** A member of GfsCdRsrc of type CdcSubh, named subh; libsgl's code doesn't read it. */
	CdcSubh subh;
	/** A member of GfsCdRsrc of type int32_t, named fmode; libsgl's code doesn't read it. */
	int32_t fmode;
	/** A member of GfsCdRsrc of type int32_t, named puid; libsgl's code doesn't read it. */
	int32_t puid;
	/** A member of GfsCdRsrc of type int32_t, named filepos; libsgl's code doesn't read it. */
	int32_t filepos;
	/** A member of GfsCdRsrc of type int32_t, named sctpos; libsgl's code doesn't read it. */
	int32_t sctpos;
	/** A member of GfsCdRsrc of type int32_t, named sfad; libsgl's code doesn't read it. */
	int32_t sfad;
	/** A member of GfsCdRsrc of type int32_t, named efad; libsgl's code doesn't read it. */
	int32_t efad;
} GfsCdRsrc;

/**
 * A struct with seventeen members that manages CD command blocks: buffer and filter tracking, pickup state, a timer,
 * status, a callback, and eight task sub-structs for set-filter, filter-connect, set-connect, get-length, request-data,
 * delete-sector, move-sector and change-directory operations. libsgl's code doesn't use it.
 */
typedef struct {
	/** A member of GfsCdbMng of type int8_t[24], named use_buf; libsgl's code doesn't read it. */
	int8_t use_buf[24];
	/** A member of GfsCdbMng of type int8_t[24], named use_filt; libsgl's code doesn't read it. */
	int8_t use_filt[24];
	/** A member of GfsCdbMng of type bool, named use_pu; libsgl's code doesn't read it. */
	bool use_pu;
	/** A member of GfsCdbMng of type int32_t, named tr_bufno; libsgl's code doesn't read it. */
	int32_t tr_bufno;
	/** A member of GfsCdbMng of type int32_t, named puid; libsgl's code doesn't read it. */
	int32_t puid;
	/** A member of GfsCdbMng of type int32_t, named timer; libsgl's code doesn't read it. */
	int32_t timer;
	/** A member of GfsCdbMng of type CdcStat, named stat; libsgl's code doesn't read it. */
	CdcStat stat;
	/**
	 * A member of GfsCdbMng of type void (*)(void *), a callback function pointer; libsgl's code doesn't read it.
	 */
	void (*func)(void *);
	/** A member of GfsCdbMng of type void *, an opaque pointer passed with func; libsgl's code doesn't read it. */
	void *obj;
	struct {
		/** A member of GfsCdbMng.tsk_setflt of type int32_t, named len; libsgl's code doesn't read it. */
		int32_t len;
		/** A member of GfsCdbMng.tsk_setflt of type int32_t, named stat; libsgl's code doesn't use it. */
		int32_t stat;
		/** A member of GfsCdbMng.tsk_setflt of type GfcdSelQu[24], named selq; libsgl's code doesn't use it. */
		GfcdSelQu selq[24];
	} tsk_setflt; /**<
	 * A member of GfsCdbMng, an anonymous struct with three members (len, stat and selq[24]) for a set-filter task;
	 * libsgl's code doesn't read it.
	 */
	struct {
		/** A member of GfsCdbMng.tsk_fltcon of type int32_t, named len; libsgl's code doesn't use it. */
		int32_t len;
		/** A member of GfsCdbMng.tsk_fltcon of type int32_t, named stat; libsgl's code doesn't use it. */
		int32_t stat;
		/**
		 * A member of GfsCdbMng.tsk_fltcon of type GfcdFconQu[24], named fconq; libsgl's code doesn't use it.
		 */
		GfcdFconQu fconq[24];
	} tsk_fltcon; /**<
	 * A member of GfsCdbMng of type struct { int32_t len; int32_t stat; GfcdFconQu fconq[24]; }, named tsk_fltcon;
	 * libsgl's code doesn't use it.
	 */
	struct {
		/** A member of GfsCdbMng.tsk_setcon of type int32_t, named stat; libsgl's code doesn't use it. */
		int32_t stat;
		/** A member of GfsCdbMng.tsk_setcon of type int32_t, named flt; libsgl's code doesn't use it. */
		int32_t flt;
	} tsk_setcon; /**<
	 * A member of GfsCdbMng of type struct { int32_t stat; int32_t flt; }, named tsk_setcon; libsgl's code doesn't
	 * use it.
	 */
	struct {
		/** A member of GfsCdbMng.tsk_getlen of type int32_t, named stat; libsgl's code doesn't use it. */
		int32_t stat;
		/** A member of GfsCdbMng.tsk_getlen of type int32_t, named bufno; libsgl's code doesn't use it. */
		int32_t bufno;
		/** A member of GfsCdbMng.tsk_getlen of type int32_t, named spos; libsgl's code doesn't use it. */
		int32_t spos;
		/** A member of GfsCdbMng.tsk_getlen of type int32_t, named usct; libsgl's code doesn't use it. */
		int32_t usct;
		/** A member of GfsCdbMng.tsk_getlen of type int32_t, named cnt; libsgl's code doesn't use it. */
		int32_t cnt;
		/** A member of GfsCdbMng.tsk_getlen of type int32_t *, named nsct; libsgl's code doesn't use it. */
		int32_t *nsct;
		/** A member of GfsCdbMng.tsk_getlen of type int32_t *, named nbyte; libsgl's code doesn't use it. */
		int32_t *nbyte;
	} tsk_getlen; /**<
	 * A member of GfsCdbMng of type struct { int32_t stat; int32_t bufno; int32_t spos; int32_t usct; int32_t cnt;
	 * int32_t *nsct; int32_t *nbyte; }, named tsk_getlen; libsgl's code doesn't use it.
	 */
	struct {
		/** A member of GfsCdbMng.tsk_reqdat of type int32_t, named stat; libsgl's code doesn't use it. */
		int32_t stat;
		/** A member of GfsCdbMng.tsk_reqdat of type int32_t, named bufno; libsgl's code doesn't use it. */
		int32_t bufno;
		/** A member of GfsCdbMng.tsk_reqdat of type int32_t, named sctpos; libsgl's code doesn't use it. */
		int32_t sctpos;
		/** A member of GfsCdbMng.tsk_reqdat of type int32_t, named nsct; libsgl's code doesn't use it. */
		int32_t nsct;
	} tsk_reqdat; /**<
	 * A member of GfsCdbMng of type struct { int32_t stat; int32_t bufno; int32_t sctpos; int32_t nsct; }, named
	 * tsk_reqdat; libsgl's code doesn't use it.
	 */
	struct {
		/** A member of GfsCdbMng.tsk_delsct of type int32_t, named stat; libsgl's code doesn't use it. */
		int32_t stat;
		/** A member of GfsCdbMng.tsk_delsct of type int32_t, named bufno; libsgl's code doesn't use it. */
		int32_t bufno;
		/** A member of GfsCdbMng.tsk_delsct of type int32_t, named sctpos; libsgl's code doesn't use it. */
		int32_t sctpos;
		/** A member of GfsCdbMng.tsk_delsct of type int32_t, named nsct; libsgl's code doesn't use it. */
		int32_t nsct;
	} tsk_delsct; /**<
	 * A member of GfsCdbMng of type struct { int32_t stat; int32_t bufno; int32_t sctpos; int32_t nsct; }, named
	 * tsk_delsct; libsgl's code doesn't use it.
	 */
	struct {
		/** A member of GfsCdbMng.tsk_movsct of type int32_t, named stat; libsgl's code doesn't use it. */
		int32_t stat;
		/** A member of GfsCdbMng.tsk_movsct of type int32_t, named dst; libsgl's code doesn't use it. */
		int32_t dst;
		/**
		 * A member of the tsk_movsct struct of GfsCdbMng of type int32_t, named src; libsgl's code doesn't read
		 * it.
		 */
		int32_t src;
		/**
		 * A member of the tsk_movsct struct of GfsCdbMng of type int32_t, named spos; libsgl's code doesn't
		 * read it.
		 */
		int32_t spos;
		/**
		 * A member of the tsk_movsct struct of GfsCdbMng of type int32_t, named snum; libsgl's code doesn't
		 * read it.
		 */
		int32_t snum;
		/**
		 * A member of the tsk_movsct struct of GfsCdbMng of type int32_t, named fmode; libsgl's code doesn't
		 * read it.
		 */
		int32_t fmode;
	} tsk_movsct; /**<
	 * A member of GfsCdbMng of type struct { int32_t stat; int32_t dst; int32_t src; int32_t spos; int32_t snum;
	 * int32_t fmode; }, named tsk_movsct; libsgl's code doesn't use it.
	 */
	struct {
		/**
		 * A member of the tsk_chgdir struct of GfsCdbMng of type int32_t, named stat; libsgl's code doesn't
		 * read it.
		 */
		int32_t stat;
		/**
		 * A member of the tsk_chgdir struct of GfsCdbMng of type int16_t, named fid; libsgl's code doesn't read
		 * it.
		 */
		int16_t fid;
		/**
		 * A member of the tsk_chgdir struct of GfsCdbMng of type int16_t, named work; libsgl's code names it in
		 * event.c at line 192, where it passes event->work to task_list_memory_block_chain_give() as a WORK
		 * pointer.
		 */
		int16_t work;
		/**
		 * A member of the tsk_chgdir struct of GfsCdbMng of type int32_t pointer, named ndir; libsgl's code
		 * doesn't read it.
		 */
		int32_t *ndir;
	} tsk_chgdir; /**<
	 * A member of GfsCdbMng of type struct holding a stat, a fid, a work and an ndir pointer, named tsk_chgdir;
	 * libsgl's code reads its work member.
	 */
} GfsCdbMng;

/** A struct of one member, a CdcFile dirrec; libsgl's code doesn't use it. */
typedef struct {
	/** A member of GfsDirId of type CdcFile, named dirrec; libsgl's code doesn't read it. */
	CdcFile dirrec;
} GfsDirId;

/** A struct of two members: a CdcFile dirrec and an int8_t fname of 12 bytes; libsgl's code doesn't use it. */
typedef struct {
	/** A member of GfsDirName of type CdcFile, named dirrec; libsgl's code doesn't read it. */
	CdcFile dirrec;
	/** A member of GfsDirName of type int8_t array of 12 elements, named fname; libsgl's code doesn't read it. */
	int8_t fname[12];
} GfsDirName;

/**
 * A struct of three members: an int32_t type, an int32_t ndir and a union dir of two pointers. GFS_Init, GFS_LoadDir
 * and GFS_SetDir take a GfsDirTbl pointer; GFS_GetDirInfo takes a GfsDirId pointer.
 */
typedef struct {
	/** A member of GfsDirTbl of type int32_t, named type; libsgl's code doesn't read it. */
	int32_t type;
	/** A member of GfsDirTbl of type int32_t, named ndir; libsgl's code doesn't read it. */
	int32_t ndir;
	union {
		/**
		 * A member of the dir union of GfsDirTbl of type GfsDirId pointer, named dir_i; libsgl's code doesn't
		 * read it.
		 */
		GfsDirId *dir_i;
		/**
		 * A member of the dir union of GfsDirTbl of type GfsDirName pointer, named dir_n; libsgl's code doesn't
		 * read it.
		 */
		GfsDirName *dir_n;
	} dir; /**<
	 * A member of GfsDirTbl of type union of GfsDirId pointer and GfsDirName pointer, named dir; libsgl's code
	 * doesn't read it.
	 */
} GfsDirTbl;

/** A struct of two members: a GfsDirTbl dirtbl and an int32_t nfile. GfsMng holds one instance named curdir. */
typedef struct {
	/** A member of GfsDirMng of type GfsDirTbl, named dirtbl; libsgl's code doesn't read it. */
	GfsDirTbl dirtbl;
	/** A member of GfsDirMng of type int32_t, named nfile; libsgl's code doesn't read it. */
	int32_t nfile;
} GfsDirMng;

/**
 * A GFS data-source descriptor for a file held in memory. Holds a pointer to the data and the fields filepos, sctpos
 * and sctnum; used as the mem member of GfsDtsrc.
 */
typedef struct {
	/**
	 * A member of GfsMemRsrc of type void *, named data. polygon.c reads it at line 201 (const PDATA * const data =
	 * kept->data) and writes it at line 293 (kept->data = data), using it to point at the polygon data buffer.
	 */
	void *data;
	/** A member of GfsMemRsrc of type int32_t, named filepos; libsgl's code doesn't read it. */
	int32_t filepos;
	/** A member of GfsMemRsrc of type int32_t, named sctpos; libsgl's code doesn't read it. */
	int32_t sctpos;
	/** A member of GfsMemRsrc of type int32_t, named sctnum; libsgl's code doesn't read it. */
	int32_t sctnum;
} GfsMemRsrc;

/**
 * A GFS data-source descriptor for a file accessed over SCSI. Holds a file identifier and position fields. Used as the
 * scsi member of GfsDtsrc.
 */
typedef struct {
	/** A member of GfsScsiRsrc of type int32_t, named fid; libsgl's code doesn't read it. */
	int32_t fid;
	/** A member of GfsScsiRsrc of type int32_t, named filepos; libsgl's code doesn't use it. */
	int32_t filepos;
	/** A member of GfsScsiRsrc of type int32_t, named sctpos; libsgl's code doesn't use it. */
	int32_t sctpos;
	/** A member of GfsScsiRsrc of type int32_t, named sctnum; libsgl's code doesn't use it. */
	int32_t sctnum;
} GfsScsiRsrc;

/**
 * A struct of two members: an int32_t ftype and a union rsrc holding a GfsCdRsrc, a GfsScsiRsrc or a GfsMemRsrc.
 * GfsFlow holds one instance named dtsrc.
 */
typedef struct {
	/** An int32_t member of GfsDtsrc, named ftype; libsgl's code doesn't use it. */
	int32_t ftype;
	union {
		/**
		 * A GfsCdRsrc member of the rsrc union in GfsDtsrc, describing a CD data source; libsgl's code doesn't
		 * use it.
		 */
		GfsCdRsrc cd;
		/**
		 * A GfsScsiRsrc member of the rsrc union in GfsDtsrc, describing a SCSI data source; libsgl's code
		 * doesn't use it.
		 */
		GfsScsiRsrc scsi;
		/**
		 * A GfsMemRsrc member of the rsrc union in GfsDtsrc, describing a memory data source; libsgl's code
		 * doesn't use it.
		 */
		GfsMemRsrc mem;
	} rsrc; /**< A union member of GfsDtsrc holding the data-source descriptor; libsgl's code doesn't use it. */
} GfsDtsrc;

/** A function pointer type taking a void pointer and an int32_t error code, used as the callback in GfsErrStat. */
typedef void (*GfsErrFunc)(void *, int32_t);

/** A struct holding the error-handling callback and its user object; libsgl's code doesn't use it. */
typedef struct {
	/** A GfsErrFunc member of GfsErrStat, the error callback function; libsgl's code doesn't use it. */
	GfsErrFunc func;
	/**
	 * A void pointer member of GfsErrStat, the user object passed to the error callback; libsgl's code doesn't use
	 * it.
	 */
	void *obj;
	/** An int32_t member of GfsErrStat, named code; libsgl's code doesn't use it. */
	int32_t code;
} GfsErrStat;

/** A struct holding a file's identification and size information; libsgl's code doesn't use it. */
typedef struct {
	/** An int32_t member of GfsFinfo holding the file identifier; libsgl's code doesn't use it. */
	int32_t fid;
	/** A CdcFile member of GfsFinfo holding the CD file information record; libsgl's code doesn't use it. */
	CdcFile finfo;
	/** An int32_t member of GfsFinfo holding the sector size; libsgl's code doesn't use it. */
	int32_t sctsz;
	/** An int32_t member of GfsFinfo holding the number of sectors; libsgl's code doesn't use it. */
	int32_t nsct;
	/** An int32_t member of GfsFinfo; libsgl's code doesn't use it. */
	int32_t lstrm;
} GfsFinfo;

/**
 * A struct holding the file flow state, including file info, data source, and sector position; libsgl's code doesn't
 * use it.
 */
typedef struct {
	/** A GfsFinfo member of GfsFlow holding the file's identification and size; libsgl's code doesn't use it. */
	GfsFinfo finfo;
	/** A GfsDtsrc member of GfsFlow holding the data source descriptor; libsgl's code doesn't use it. */
	GfsDtsrc dtsrc;
	/** A member of GfsFlow of type int32_t, named gmode; libsgl's code doesn't read it. */
	int32_t gmode;
	/** A member of GfsFlow of type int32_t, named stat; libsgl's code doesn't read it. */
	int32_t stat;
	/** A member of GfsFlow of type int32_t, named sct; libsgl's code doesn't read it. */
	int32_t sct;
	/** A member of GfsFlow of type int32_t, named sctcnt; libsgl's code doesn't read it. */
	int32_t sctcnt;
	/** A member of GfsFlow of type int32_t, named sctmax; libsgl's code doesn't read it. */
	int32_t sctmax;
} GfsFlow;

/**
 * A function-pointer type returning int32_t and taking a void pointer and an int32_t, the type of GfsTrans.tfunc;
 * libsgl's code doesn't use it.
 */
typedef int32_t (*GfsTransFunc)(void *, int32_t);

/**
 * The transport state of a GFS transfer: holds a buffer, progress counters, a callback and a mode; libsgl's code sets
 * only its mode member, from _sgl_system.tv in list.c.
 */
typedef struct {
	/** A member of GfsTrans of type void *, named buf; libsgl's code doesn't use it. */
	void *buf;
	/** A member of GfsTrans of type int32_t, named size; libsgl's code doesn't use it. */
	int32_t size;
	/** A member of GfsTrans of type int32_t, named wp; libsgl's code doesn't use it. */
	int32_t wp;
	/** A member of GfsTrans of type GfdpHn, named dps; libsgl's code doesn't use it. */
	GfdpHn dps;
	/** A member of GfsTrans of type GfdpHn, named dpd; libsgl's code doesn't use it. */
	GfdpHn dpd;
	/** A member of GfsTrans of type int32_t, named tsctmax; libsgl's code doesn't use it. */
	int32_t tsctmax;
	/** A member of GfsTrans of type int32_t, named tsct; libsgl's code doesn't use it. */
	int32_t tsct;
	/** A member of GfsTrans of type int32_t, named tsctcnt; libsgl's code doesn't use it. */
	int32_t tsctcnt;
	/** A member of GfsTrans of type int32_t, named tbytcnt; libsgl's code doesn't use it. */
	int32_t tbytcnt;
	/** A member of GfsTrans of type void *, named obj; libsgl's code doesn't use it. */
	void *obj;
	/** A member of GfsTrans of type GfsTransFunc, named tfunc; libsgl's code doesn't use it. */
	GfsTransFunc tfunc;
	/** A member of GfsTrans of type int32_t, named unit; libsgl's code doesn't use it. */
	int32_t unit;
	/** A member of GfsTrans of type bool, named active; libsgl's code doesn't use it. */
	bool active;
	/** A member of GfsTrans of type int32_t, named stat; libsgl's code doesn't use it. */
	int32_t stat;
	/** A member of GfsTrans of type int32_t, named mode; libsgl's code sets it from _sgl_system.tv in list.c. */
	int32_t mode;
} GfsTrans;

/**
 * A struct representing an open file, combining its flow, transfer state, and file status; libsgl's code doesn't use
 * it.
 */
typedef struct {
	/** A bool member of GfsFile indicating whether the file slot is in use; libsgl's code doesn't use it. */
	bool used;
	/** An int32_t member of GfsFile holding the access mode; libsgl's code doesn't use it. */
	int32_t amode;
	/** An int32_t member of GfsFile holding the access status; libsgl's code doesn't use it. */
	int32_t astat;
	/** A GfsFlow member of GfsFile holding the file's flow state; libsgl's code doesn't use it. */
	GfsFlow flow;
	/** A GfsTrans member of GfsFile holding the file's transfer state; libsgl's code doesn't use it. */
	GfsTrans trans;
} GfsFile;

/** A struct of four function pointers, flowin, stopin, seek and tell; libsgl's code doesn't use it. */
typedef struct {
	/**
	 * An int32_t function pointer member of GfsFileFunc taking a GfsFlow pointer and returning int32_t, the flow-in
	 * operation; libsgl's code doesn't use it.
	 */
	int32_t (*flowin)(GfsFlow *);
	/**
	 * A void function pointer member of GfsFileFunc taking a GfsFlow pointer and a bool, the stop-in operation;
	 * libsgl's code doesn't use it.
	 */
	void (*stopin)(GfsFlow *, bool);
	/**
	 * An int32_t function pointer member of GfsFileFunc taking a GfsFlow pointer and an int32_t, the seek
	 * operation; libsgl's code doesn't use it.
	 */
	int32_t (*seek)(GfsFlow *, int32_t);
	/**
	 * An int32_t function pointer member of GfsFileFunc taking a GfsFlow pointer and returning int32_t, the tell
	 * operation; libsgl's code doesn't use it.
	 */
	int32_t (*tell)(GfsFlow *);
} GfsFileFunc;

/**
 * A handle to an open GFS file, defined as a pointer to GfsFile. Passed to the file-level GFS functions (GFS_Close,
 * GFS_Fread, GFS_Seek, GFS_Tell, GFS_GetFileInfo, GFS_GetFileSize, GFS_IsEof, GFS_ByteToSct).
 */
typedef GfsFile *GfsHn;

/** The server state for open files in GFS: holds the table of open file handles and the count of them. */
typedef struct {
	/** A member of GfsSvr of type GfsHn[24], an array of open file handles; libsgl's code doesn't use it. */
	GfsHn access_file[24];
	/** A member of GfsSvr of type int32_t, the count of open files; libsgl's code doesn't use it. */
	int32_t nfile;
} GfsSvr;

/**
 * The top-level GFS manager structure. Tracks open files, the current directory, data sources, error state and the CD
 * command block manager. Its last member is file, declared GfsFile file[1].
 */
typedef struct {
	/** A member of GfsMng of type int32_t, named openmax; libsgl's code doesn't read it. */
	int32_t openmax;
	/** A member of GfsMng of type GfsFileFunc[3], named functbl; libsgl's code doesn't read it. */
	GfsFileFunc functbl[3];
	/** A member of GfsMng of type GfsSvr, named svr; libsgl's code doesn't read it. */
	GfsSvr svr;
	/** A member of GfsMng of type GfsDirMng, named curdir; libsgl's code doesn't read it. */
	GfsDirMng curdir;
	/** A member of GfsMng of type GfsHn, named pickup; libsgl's code doesn't read it. */
	GfsHn pickup;
	/** A member of GfsMng of type int32_t, named sfad; libsgl's code doesn't read it. */
	int32_t sfad;
	/** A member of GfsMng of type int32_t, named efad; libsgl's code doesn't read it. */
	int32_t efad;
	/** A member of GfsMng of type GfsHn, named trans; libsgl's code doesn't read it. */
	GfsHn trans;
	/** A member of GfsMng of type GfsErrStat, named error; libsgl's code doesn't read it. */
	GfsErrStat error;
	/** A member of GfsMng of type uint32_t, named flags; libsgl's code doesn't read it. */
	uint32_t flags;
	/** A member of GfsMng of type int32_t, named timer; libsgl's code doesn't read it. */
	int32_t timer;
	/** A member of GfsMng of type GfsCdbMng, named cdb; libsgl's code doesn't read it. */
	GfsCdbMng cdb;
	/** A member of GfsMng of type GfsDataPack, named srcpk; libsgl's code doesn't read it. */
	GfsDataPack srcpk;
	/** A member of GfsMng of type GfsDataPack, named dstpk; libsgl's code doesn't read it. */
	GfsDataPack dstpk;
	/** A member of GfsMng of type uint8_t[2048], named sect_buf; libsgl's code doesn't read it. */
	uint8_t sect_buf[2048];
	/**
	 * A member of GfsMng of type GfsFile[1], named file; a flexible array of open file slots; libsgl's code doesn't
	 * read it.
	 */
	GfsFile file[1];
} GfsMng;

/** The type of directory entry: distinguishes between an ID-based directory and a name-based directory. */
enum GfsDirType {
	/** The value 0: selects directory entries identified by file ID. */
	GFS_DIR_ID = 0,
	/** The value 1: selects directory entries identified by file name. */
	GFS_DIR_NAME = 1,
};

/**
 * The enumeration GfsSeekMode, whose enumerators are GFS_SEEK_SET (0), GFS_SEEK_CUR (1) and GFS_SEEK_END (2); libsgl's
 * code doesn't use it.
 */
enum GfsSeekMode {
	/** The value 0: the enumerator GFS_SEEK_SET of GfsSeekMode; libsgl's code doesn't use it. */
	GFS_SEEK_SET = 0,
	/** The value 1: the enumerator GFS_SEEK_CUR of GfsSeekMode; libsgl's code doesn't use it. */
	GFS_SEEK_CUR = 1,
	/** The value 2: the enumerator GFS_SEEK_END of GfsSeekMode; libsgl's code doesn't use it. */
	GFS_SEEK_END = 2,
};

/**
 * How many of the file's sectors, 2048 bytes each, that many bytes take, rounded up. The bytes count as a number
 * without a sign, so a negative count gives a large number, or 0 from -1 to -2047.
 *
 * @return The sectors.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern GfsHn file;
 * extern int32_t arg1;
 * int32_t result = GFS_ByteToSct(file, arg1);
 * @endcode
 */
extern int32_t GFS_ByteToSct(GfsHn, int32_t);
/**
 * Closes a file GFS_Open gave. An SGL exception: a file closed twice counts twice, so that one more can be open after
 * it.
 *
 * ### Example
 * @code{.c}
 * extern GfsHn file; // the program's own
 * GFS_Close(file);
 * @endcode
 */
extern void GFS_Close(GfsHn);
/**
 * Reads sectors of an open file from its place into memory, whole sectors, waiting for them: the arguments are the
 * file, how many sectors at most, where the bytes go and how many bytes at most. Nothing past the bytes asked for or
 * the file's end is written. The place moves on by the sectors read, however many bytes were asked for. The bytes come
 * through Janus's cd_block_ahead_read: a file read in order is one Play, whatever the pieces.
 *
 * @return The bytes read, 0 at the file's end and for 0 sectors, or GFS_ERR_CDRD when the disc can't be read.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern GfsHn file;
 * extern int32_t arg1;
 * extern uint8_t arg2[];
 * extern int32_t arg3;
 * int32_t result = GFS_Fread(file, arg1, arg2, arg3);
 * @endcode
 */
extern int32_t GFS_Fread(GfsHn, int32_t, void *, int32_t);
/**
 * What the folder in use says of the entry at a place: its first sector's frame address, its size in bytes and its
 * attribute (128 a folder, 1 the last entry of the table).
 *
 * @return GFS_ERR_OK, or GFS_ERR_FID for no such place, with nothing written.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern int32_t arg1;
 * extern GfsDirId arg2[];
 * int32_t result = GFS_GetDirInfo(arg1, arg2);
 * @endcode
 */
extern int32_t GFS_GetDirInfo(int32_t, GfsDirId *);
/**
 * What an open file is: its place in the folder it was opened from, its file number, its size in bytes and its
 * attribute, as GFS_GetDirInfo gives it. Any of the four can be NULL.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern GfsHn file;
 * extern int32_t arg1[];
 * extern int32_t arg2[];
 * extern int32_t arg3[];
 * extern int32_t arg4[];
 * GFS_GetFileInfo(file, arg1, arg2, arg3, arg4);
 * @endcode
 */
extern void GFS_GetFileInfo(GfsHn, int32_t *, int32_t *, int32_t *, int32_t *);
/**
 * What an open file measures: its sector's bytes, 2048, how many sectors it has, and the bytes of the last one, 2048
 * for a whole number of sectors and for an empty file. Any of the three can be NULL.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern GfsHn file;
 * extern int32_t arg1[];
 * extern int32_t arg2[];
 * extern int32_t arg3[];
 * GFS_GetFileSize(file, arg1, arg2, arg3);
 * @endcode
 */
extern void GFS_GetFileSize(GfsHn, int32_t *, int32_t *, int32_t *);
/**
 * Starts the disc's files: reads the root folder into the program's table, up to the table's ndir entries, with "." at
 * 0 and ".." at 1, and takes the program's work area, GFS_WORK_SIZE(n) bytes at a multiple of 4. The first argument is
 * how many files can be open at once, 1 to 24; GFS_Load needs one of them while it works. The folder is read by Janus's
 * cdfs_filelist_walk_all.
 *
 * @return How many entries the table got, or a negative number: GFS_ERR_OPENMAX for a count outside 1 to 24,
 * GFS_ERR_ALIGN for a work area off a multiple of 4, GFS_ERR_CDOPEN with the drive's door open, GFS_ERR_CDRD when the
 * disc can't be read.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern int32_t arg1;
 * extern uint8_t arg2[];
 * extern GfsDirTbl arg3[];
 * int32_t result = GFS_Init(arg1, arg2, arg3);
 * @endcode
 */
extern int32_t GFS_Init(int32_t, void *, GfsDirTbl *);
/**
 * Whether an open file's place is its end.
 *
 * @return true at the end, which an empty file is at from the start, and false before it.
 *
 * ### Example
 * @code{.c}
 * extern GfsHn file; // the program's own
 * bool result = GFS_IsEof(file);
 * @endcode
 */
extern bool GFS_IsEof(GfsHn);
/**
 * Reads a file of the folder in use into memory, whole sectors in one Play, waiting for them: the arguments are the
 * file's place, the sector of 2048 bytes to start from, where the bytes go and how many at most. Nothing past the
 * file's end is written. The bytes come through Janus's cd_block_sectors_read.
 *
 * @return The bytes read, 0 from the file's own end, or a negative number: GFS_ERR_FID for no such place,
 * GFS_ERR_NOHNDL with as many files open as GFS_Init's number, GFS_ERR_OFS for a sector outside the file (after it one
 * file less can be open, as SGL's), GFS_ERR_CDOPEN with the drive's door open, GFS_ERR_CDRD when the disc can't be
 * read.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern int32_t arg1;
 * extern int32_t arg2;
 * extern uint8_t arg3[];
 * extern int32_t arg4;
 * int32_t result = GFS_Load(arg1, arg2, arg3, arg4);
 * @endcode
 */
extern int32_t GFS_Load(int32_t, int32_t, void *, int32_t);
/**
 * Reads the folder at a place of the folder in use into the program's table, up to the table's ndir entries, with "."
 * at 0 and ".." at 1. The folder in use stays until GFS_SetDir, unless the table is the one in use. The folder is read
 * by Janus's cdfs_filelist_walk_all.
 *
 * @return How many entries the table got, or a negative number: GFS_ERR_FID for no such place, GFS_ERR_DIR for a file.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern int32_t arg1;
 * extern GfsDirTbl arg2[];
 * int32_t result = GFS_LoadDir(arg1, arg2);
 * @endcode
 */
extern int32_t GFS_LoadDir(int32_t, GfsDirTbl *);
/**
 * The place in the folder in use of a file's name, by its first 12 characters, upper and lower case being different.
 * The table must hold names (GFS_DIR_NAME).
 *
 * @return Its place in the table, or GFS_ERR_NEXIST for no such name, or GFS_ERR_NONAME when the table holds no names.
 *
 * ### Example
 * @code{.c}
 * extern int8_t arg1[]; // the program's own
 * int32_t result = GFS_NameToId(arg1);
 * @endcode
 */
extern int32_t GFS_NameToId(int8_t *);
/**
 * Opens a file of the folder in use by its place, in the work area GFS_Init was given; nothing is read from the disc.
 *
 * @return The open file, or NULL for no such place or with as many open as GFS_Init's count allows.
 *
 * ### Example
 * @code{.c}
 * extern int32_t arg1; // the program's own
 * GfsHn result = GFS_Open(arg1);
 * @endcode
 */
extern GfsHn GFS_Open(int32_t);
/**
 * Moves an open file's place, in sectors from its start (GFS_SEEK_SET), from its place (GFS_SEEK_CUR) or from its end
 * (GFS_SEEK_END). The start and the end are places too.
 *
 * @return The new place, or a negative number with the place as it was: GFS_ERR_SEEK for a place outside the file,
 * GFS_ERR_ORG for another third argument.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern GfsHn file;
 * extern int32_t arg1;
 * extern int32_t arg2;
 * int32_t result = GFS_Seek(file, arg1, arg2);
 * @endcode
 */
extern int32_t GFS_Seek(GfsHn, int32_t, int32_t);
/**
 * Makes the folder in the program's table the one in use. The table isn't checked: its entries go up to the one
 * GFS_LoadDir marked as the last, or to its ndir with none marked. A file already open can still be read.
 *
 * @return GFS_ERR_OK.
 *
 * ### Example
 * @code{.c}
 * extern GfsDirTbl arg1[]; // the program's own
 * int32_t result = GFS_SetDir(arg1);
 * @endcode
 */
extern int32_t GFS_SetDir(GfsDirTbl *);
/**
 * An open file's place, in sectors from its start.
 *
 * @return The place.
 *
 * ### Example
 * @code{.c}
 * extern GfsHn file; // the program's own
 * int32_t result = GFS_Tell(file);
 * @endcode
 */
extern int32_t GFS_Tell(GfsHn);

#ifdef __cplusplus
}
#endif

#include "sega_gfs_macros.h"

#endif /* _JANUS_SGL_SEGA_GFS_H_ */
