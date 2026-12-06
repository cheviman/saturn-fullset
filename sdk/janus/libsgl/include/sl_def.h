/**
 *    Name:         sl_def.h
 *    Description:  SGL's header of this name, the 324 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

#ifndef _JANUS_SGL_SL_DEF_H_
#define _JANUS_SGL_SL_DEF_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
#define CC_EXT 0x400
#define CC_PR_CN 1
#define CC_PR_cn 2
#define CC_pr_CN 0
#define CHAR_SIZE_1x1 0
#define CHAR_SIZE_2x2 1
#define CL128Bnk 24
#define CL16Bnk 0
#define CL256Bnk 32
#define CL32KRGB 40
#define CL64Bnk 16
#define CL_Gouraud 4
#define CL_Half 2
#define CL_Replace 0
#define CL_Shadow 1
#define CL_Trans 3
#define CN_10BIT 0
#define CN_12BIT 0x4000
#define COL_TYPE_16 0
#define COL_TYPE_256 16
#define CRM16_2048 1
#define CURRENT 0
#define Dual_Plane 1
#define ECdis 128
#define ECenb 0
#define FUNC_Line 6
#define FUNC_PolyLine 5
#define FUNC_Polygon 4
#define FUNC_Texture 2
#define FUNC_UserClip 8
#define HSSoff 0
#define HSSon 0x1000
#define K_2WORD 0
#define K_DOT 32
#define K_FIX 64
#define K_LINE 0
#define K_OFF 0
#define K_ON 1
#define Line 64
#define MEGA_ID_StnShooting 10
#define MESHoff 0
#define MESHon 0x100
#define NBG0ON 1
#define NBG1ON 2
#define NBG2ON 4
#define NBG3ON 8
#define No_Gouraud 0
#define No_Option 0
#define No_Palet 0
#define No_Texture 0
#define PER_ID_NotConnect 255
#define PER_ID_StnShooting 37
#define PL_SIZE_1x1 0
#define PL_SIZE_2x1 1
#define PL_SIZE_2x2 3
#define PNB_1WORD 0x8000
#define PNB_2WORD 0
#define Page 0x1000
#define Pclpoff 0x800
#define Pclpon 0
#define RA 0
#define RB 1
#define RBG0ON 16
#define SPRON 64
#define SPdis 64
#define Single_Plane 0
#define SoundRAM 0x25A00000
#define SpriteVRAM 0x25C00000
#define UseClip 64
#define UseDepth 16
#define UseGouraud 128
#define UseLight 8
#define UseNearClip 64
#define UsePalette 32
#define UseTexture 4
#define VDP2_COLRAM 0x25F00000
#define VDP2_VRAM_A0 0x25E00000
#define VDP2_VRAM_A1 0x25E20000
#define VDP2_VRAM_B0 0x25E40000
#define VDP2_VRAM_B1 0x25E60000
#define Window_In 0x400
#define Window_Out 0x600
#define ZOOM_1 0
#define ZOOM_HALF 1
#define ZOOM_QUARTER 2
#define _Mono 0
#define _PCM16Bit 0
#define _PCM8Bit 16
#define _Stereo 128
#define bmNBG0 1
#define bmNBG1 0
#define bmRBG0 3
#define scnNBG0 1
#define scnNBG1 0
#define scnNBG2 3
#define scnNBG3 2
#define scnRBG0 5
#define scnSPR0 (-7)
#define scnSPR1 (-8)
#define scnSPR2 (-5)
#define scnSPR3 (-6)
#define scnSPR4 (-3)
#define scnSPR5 (-4)
#define scnSPR6 (-1)
#define scnSPR7 (-2)
#define sprHVflip 0x40032
#define sprHflip 0x40012
#define sprLine (-1073741818)
#define sprNoflip 0x40002
#define sprPolyLine (-1073741819)
#define sprPolygon (-1073741820)
#define sprVflip 0x40022

struct evnt;
struct rdat;
struct work;

typedef int16_t ANGLE;

typedef struct {
	uint8_t flag;
	uint8_t sort;
	uint16_t texno;
	uint16_t atrb;
	uint16_t colno;
	uint16_t gstb;
	uint16_t dir;
} ATTR;

typedef struct evnt EVENT;

typedef int32_t FIXED;

typedef uint16_t GOURAUDTBL[4];

typedef struct {
	uint8_t mode;
	uint8_t channel;
	uint8_t level;
	int8_t pan;
	uint16_t pitch;
	uint8_t eflevelR;
	uint8_t efselectR;
	uint8_t eflevelL;
	uint8_t efselectL;
} PCM;

typedef FIXED POINT[3];

typedef FIXED VECTOR[3];

typedef struct {
	VECTOR norm;
	uint16_t Vertices[4];
} POLYGON;

typedef struct {
	POINT *pntbl;
	uint32_t nbPoint;
	POLYGON *pltbl;
	uint32_t nbPolygon;
	ATTR *attbl;
} PDATA;

typedef struct {
	uint8_t id;
	uint8_t ext;
	uint16_t data;
	uint16_t push;
	uint16_t pull;
	uint8_t x;
	uint8_t y;
	uint8_t z;
	uint8_t dummy1;
	uint32_t dummy2[3];
} PerAnalog;

typedef struct {
	uint8_t id;
	uint8_t ext;
	uint16_t data;
	uint16_t push;
	uint16_t pull;
	uint32_t dummy2[4];
} PerDigital;

typedef struct {
	uint8_t id;
	uint8_t ext;
	uint16_t data;
	uint16_t push;
	uint16_t pull;
	uint16_t x;
	uint16_t y;
	uint32_t dummy2[3];
} PerPoint;

typedef struct rdat ROTSCROLL;

typedef struct {
	uint16_t CTRL;
	uint16_t LINK;
	uint16_t PMOD;
	uint16_t COLR;
	uint16_t SRCA;
	uint16_t SIZE;
	int16_t XA;
	int16_t YA;
	int16_t XB;
	int16_t YB;
	int16_t XC;
	int16_t YC;
	int16_t XD;
	int16_t YD;
	uint16_t GRDA;
	uint16_t DMMY;
} SPRITE;

typedef struct {
	uint16_t texno;
	uint16_t atrb;
	uint16_t colno;
	uint16_t gstb;
	uint16_t dir;
} SPR_ATTR;

typedef struct {
	uint16_t year;
	uint8_t month;
	uint8_t date;
	uint8_t hour;
	uint8_t minute;
	uint8_t second;
	uint8_t dummy;
} SmpcDateTime;

typedef struct {
	uint8_t cond;
	uint8_t dummy1;
	uint16_t dummy2;
	SmpcDateTime rtc;
	uint8_t ctg;
	uint8_t area;
	uint16_t system;
	uint32_t smem;
} SmpcStatus;

typedef struct {
	uint16_t Hsize;
	uint16_t Vsize;
	uint16_t CGadr;
	uint16_t HVsize;
} TEXTURE;

typedef struct work WORK;

typedef struct {
	POINT *pntbl;
	uint32_t nbPoint;
	POLYGON *pltbl;
	uint32_t nbPolygon;
	ATTR *attbl;
	VECTOR *vntbl;
} XPDATA;

enum SmpcCommand {
	SMPC_MSHON = 0,
	SMPC_SSHON = 1,
	SMPC_SSHOFF = 2,
	SMPC_SNDON = 3,
	SMPC_SNDOFF = 4,
	SMPC_CDON = 5,
	SMPC_CDOFF = 6,
	SMPC_SYSRES = 7,
	SMPC_CKC352 = 8,
	SMPC_CKC320 = 9,
	SMPC_NMIREQ = 10,
	SMPC_RESENA = 11,
	SMPC_RESDIS = 12,
	SMPC_GETSTS = 13,
	SMPC_GETPER = 14,
	SMPC_SETMEM = 15,
	SMPC_SETTIM = 16,
	SMPC_CMDMAX = 17,
};

enum SmpcExtLatch {
	SMPC_EXL_ENA = 0,
	SMPC_EXL_DIS = 1,
};

enum SmpcSelect {
	SMPC_SH2_DIRECT = 0,
	SMPC_CONTROL = 1,
};

enum SmpcWaitMode {
	SMPC_NO_WAIT = 0,
	SMPC_WAIT = 1,
};

enum base {
	SORT_BFR = 0,
	SORT_MIN = 1,
	SORT_MAX = 2,
	SORT_CEN = 3,
};

enum booleanLogic {
	FALSE = 0,
	TRUE = 1,
};

enum booleanSwitch {
	OFF = 0,
	ON = 1,
};

enum ps {
	X = 0,
	Y = 1,
	Z = 2,
	XYZ = 3,
	XYZS = 4,
	XYZSS = 5,
	XY = 2,
	S = 3,
	Sh = 3,
	Sv = 4,
};

struct evnt {
	WORK *work;
	struct evnt *next;
	struct evnt *before;
	void (*exad)(void);
	uint8_t user[112];
};

struct rdat {
	FIXED XST;
	FIXED YST;
	FIXED ZST;
	FIXED DXST;
	FIXED DYST;
	FIXED DX;
	FIXED DY;
	FIXED MATA;
	FIXED MATB;
	FIXED MATC;
	FIXED MATD;
	FIXED MATE;
	FIXED MATF;
	int16_t PX;
	int16_t PY;
	int16_t PZ;
	int16_t dummy0;
	int16_t CX;
	int16_t CY;
	int16_t CZ;
	int16_t dummy1;
	FIXED MX;
	FIXED MY;
	FIXED KX;
	FIXED KY;
	uint32_t KAST;
	int32_t DKAST;
	int32_t DKA;
};

struct work {
	struct work *next;
	uint8_t user[60];
};

/* What the program defines and the library reads (the work area), and what the library
 * defines and the program reads: interface.json's defined_by. */
extern const void *CLOfstBuf; /* defined by the program */
extern const void *CommandBuf; /* defined by the program */
extern EVENT EventBuf[]; /* defined by the program */
extern const uint16_t EventSize; /* defined by the program */
extern const void *MasterStack; /* defined by the program */
extern const uint16_t MaxEvents; /* defined by the program */
extern const uint16_t MaxPolygons; /* defined by the program */
extern const uint16_t MaxVertices; /* defined by the program */
extern const uint16_t MaxWorks; /* defined by the program */
extern const uint32_t PCM_WkSize; /* defined by the program */
extern const void *PCM_Work; /* defined by the program */
extern const void *Pbuffer; /* defined by the program */
extern EVENT * RemainEvent[]; /* defined by the program */
extern WORK * RemainWork[]; /* defined by the program */
extern PerDigital *Smpc_Peripheral; /* defined by the library */
extern SmpcStatus *Smpc_Status; /* defined by the library */
extern const void *SortList; /* defined by the program */
extern const uint32_t SortListSize; /* defined by the program */
extern const void *SpriteBuf; /* defined by the program */
extern const uint32_t SpriteBufSize; /* defined by the program */
extern const void *TransList; /* defined by the program */
extern WORK WorkBuf[]; /* defined by the program */
extern const uint16_t WorkSize; /* defined by the program */
extern const void *Zbuffer; /* defined by the program */

extern void DMA_ScuMemCopy(void *, void *, uint32_t);
extern void sl16MapRA(uint8_t *);
extern void sl16MapRB(uint8_t *);
extern void sl1MapRA(void *);
extern void sl1MapRB(void *);
extern void slBMPalette(uint16_t, uint16_t);
extern void slBack1ColSet(void *, uint16_t);
extern void slBitMapNbg0(uint16_t, uint16_t, void *);
extern void slBitMapNbg1(uint16_t, uint16_t, void *);
extern void slBitMapRbg0(uint16_t, uint16_t, void *);
extern FIXED slCalcPoint(FIXED, FIXED, FIXED, FIXED *);
extern FIXED slCalcVector(FIXED *, FIXED *);
extern void slCharNbg0(uint16_t, uint16_t);
extern void slCharNbg1(uint16_t, uint16_t);
extern void slCharNbg2(uint16_t, uint16_t);
extern void slCharNbg3(uint16_t, uint16_t);
extern void slCharRbg0(uint16_t, uint16_t);
extern bool slCheckIntBackSet(void);
extern FIXED slCheckOnScreen(FIXED *, FIXED);
extern void slCloseEvent(EVENT *);
extern void slColOffsetA(int16_t, int16_t, int16_t);
extern void slColOffsetAUse(uint16_t);
extern void slColOffsetB(int16_t, int16_t, int16_t);
extern void slColOffsetBUse(uint16_t);
extern void slColOffsetOn(uint16_t);
extern void slColRAMMode(uint16_t);
extern void slColRate(int16_t, uint16_t);
extern void slColorCalc(uint16_t);
extern void slColorCalcOn(uint16_t);
extern FIXED slConvert3Dto2DFX(FIXED *, FIXED *);
extern void slCurColor(uint16_t);
extern void slCurRpara(uint16_t);
extern void slDMACopy(void *, void *, uint32_t);
extern void slDMAWait(void);
extern uint32_t slDec2Hex(uint32_t);
extern bool slDispPolygon(PDATA *, uint16_t);
extern bool slDispSprite4P(FIXED *, FIXED, SPR_ATTR *);
extern bool slDispSpriteHV(FIXED *, SPR_ATTR *, ANGLE);
extern bool slDynamicFrame(uint16_t);
extern void slExecuteEvent(void);
extern EVENT * slGetEvent(void);
extern void slGetMatrix(FIXED (*)[3]);
extern uint8_t slGetPortData1(void);
extern uint8_t slGetPortData2(void);
extern WORK * slGetWork(void);
extern void slGouraudTblCopy(void);
extern void slInitEvent(void);
extern void slInitGouraud(GOURAUDTBL (*), uint32_t, uint32_t, uint8_t *);
extern void slInitSound(uint8_t *, uint32_t, uint8_t *, uint32_t);
extern void slInitSystem(uint16_t, TEXTURE *, int8_t);
extern bool slIntBackCancel(void);
extern void slIntFunction(void (*) (void));
extern void slInversMatrix(void);
extern void slKtableRA(void *, uint16_t);
extern void slKtableRB(void *, uint16_t);
extern void slLight(FIXED *);
extern void slLoadMatrix(FIXED (*)[3]);
extern void slLookAt(FIXED *, FIXED *, ANGLE);
extern void slMakeKtable(void *);
extern void slMapNbg0(void *, void *, void *, void *);
extern void slMapNbg1(void *, void *, void *, void *);
extern void slMapNbg2(void *, void *, void *, void *);
extern void slMapNbg3(void *, void *, void *, void *);
extern void slMultiMatrix(FIXED (*)[3]);
extern void slNearClipFlag(uint32_t);
extern void slOverPatRA(uint16_t);
extern void slOverPatRB(uint16_t);
extern void slOverRA(uint16_t);
extern void slOverRB(uint16_t);
extern bool slPCMOff(PCM *);
extern int8_t slPCMOn(PCM *, void *, uint32_t);
extern bool slPCMParmChange(PCM *);
extern bool slPCMStat(PCM *);
extern void slPageNbg0(void *, void *, uint16_t);
extern void slPageNbg1(void *, void *, uint16_t);
extern void slPageNbg2(void *, void *, uint16_t);
extern void slPageNbg3(void *, void *, uint16_t);
extern void slPageRbg0(void *, void *, uint16_t);
extern void slPerspective(ANGLE);
extern void slPlaneNbg0(uint16_t);
extern void slPlaneNbg1(uint16_t);
extern void slPlaneNbg2(uint16_t);
extern void slPlaneNbg3(uint16_t);
extern void slPlaneRA(uint16_t);
extern void slPlaneRB(uint16_t);
extern bool slPopMatrix(void);
extern void slPriority(int16_t, uint16_t);
extern bool slPushMatrix(void);
extern bool slPushUnitMatrix(void);
extern bool slPutPolygon(PDATA *);
extern bool slPutPolygonS(PDATA *);
extern void slPutPolygonX(XPDATA *, FIXED *);
extern bool slRequestCommand(uint8_t, uint8_t);
extern void slReturnEvent(EVENT *);
extern void slReturnWork(WORK *);
extern void slRotAX(FIXED, FIXED, FIXED, ANGLE);
extern void slRotX(ANGLE);
extern void slRotXSC(FIXED, FIXED);
extern void slRotY(ANGLE);
extern void slRotYSC(FIXED, FIXED);
extern void slRotZ(ANGLE);
extern void slRotZSC(FIXED, FIXED);
extern void slRparaInitSet(ROTSCROLL *);
extern void slRparaMode(uint16_t);
extern void slScale(FIXED, FIXED, FIXED);
extern bool slScrAutoDisp(uint32_t);
extern void slScrMatConv(void);
extern void slScrMatSet(void);
extern void slScrPosNbg0(FIXED, FIXED);
extern void slScrPosNbg1(FIXED, FIXED);
extern void slScrPosNbg2(FIXED, FIXED);
extern void slScrPosNbg3(FIXED, FIXED);
extern void slScrScaleNbg0(FIXED, FIXED);
extern void slScrScaleNbg1(FIXED, FIXED);
extern void slScrTransparent(uint16_t);
extern void slSetAmbient(uint16_t);
extern void slSetDepthLimit(uint32_t, uint16_t, uint16_t);
extern void slSetDepthTbl(uint16_t *, uint16_t, uint16_t);
extern EVENT * slSetEvent(void (*) (void));
extern EVENT * slSetEventNext(EVENT *, void (*) (void));
extern void slSetFlatColor(uint16_t);
extern void slSetGouraudColor(uint16_t);
extern void slSetGouraudTbl(uint16_t *);
extern void slSetPortData1(uint8_t);
extern void slSetPortData2(uint8_t);
extern bool slSetPortDir1(uint8_t);
extern bool slSetPortDir2(uint8_t);
extern bool slSetPortExt1(uint8_t);
extern bool slSetPortExt2(uint8_t);
extern bool slSetPortSelect1(uint8_t);
extern bool slSetPortSelect2(uint8_t);
extern bool slSetSprite(SPRITE *, FIXED);
extern void slSlaveFunc(void (*) (void *), void *);
extern void slSpriteCCalcCond(uint16_t);
extern void slSpriteCCalcNum(uint16_t);
extern void slSynch(void);
extern void slTVOff(void);
extern void slTVOn(void);
extern void slTranslate(FIXED, FIXED, FIXED);
extern void slTransposeMatrix(void);
extern void slUnitAngle(FIXED (*)[3]);
extern void slUnitMatrix(FIXED (*)[3]);
extern void slUnitTranslate(FIXED (*)[3]);
extern bool slWindow(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t);
extern void slZdspLevel(uint16_t);
extern void slZoomMode(uint16_t, uint16_t);

#ifdef __cplusplus
}
#endif

#include "sl_def_macros.h"

#endif /* _JANUS_SGL_SL_DEF_H_ */
