/**
 *    Name:         gfs.c
 *    Description:  SGL's files of the disc by their place in a folder (#932, #933): GFS_Init, GFS_NameToId, GFS_Load,
 *                  the folders, and the open files, from spec/sgl/cd.md
 *    Version:      0.3.0
 *    Created:      21-12-2026
 *    Modified:     25-12-2026 (0.3.0: as many files open as GFS_Init's number, and the drive's door, #948);
 *                  24-12-2026 (0.2.1: GFS_Fread leaves the drive reading on for the next one, #1023);
 *                  24-12-2026 (0.2.0: GFS_LoadDir, GFS_SetDir, GFS_GetDirInfo, GFS_Fread, GFS_Seek, GFS_Tell, GFS_IsEof,
 *                  GFS_ByteToSct and GFS_GetFileInfo, #933)
 *    Author:       Sebastian Toyos
 *
 *    The folder is read by Janus's walk of the ISO 9660 records (cdfs_filelist_walk_all), and a file's bytes by its
 *    cd_block_sectors_read, whole sectors in one Play, or cd_block_ahead_read for an open file's. What is SGL's here is
 *    the table in the program's memory, the files' numbers, their places in the folder in use with "." at 0 and ".." at
 *    1, and what each call returns.
 *
 *    The work area is the program's, GFS_WORK_SIZE(n) bytes (sega_gfs_macros.h): a GfsMng and its files. The table's
 *    entries stay in the program's memory and are read there at each call, as SGL does (cd.md, GFS_LoadDir).
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cd-block.h>
#include <fs/cd/cdfs.h>

#include "include/sega_gfs.h"
#include "include/sega_gfs_macros.h"

/* GFS_Init's range: 0 and 25 are GFS_ERR_OPENMAX (cd.md), and a GfsSvr has room for 24 files. */
#define GFS_OPEN_MAX		24
#define GFS_WORK_ALIGN		4

/* The attribute of a record (cd.md, GFS_GetDirInfo): 128 a folder, 1 the last entry of the table, 0 any other. */
#define GFS_ATR_FOLDER		0x80
#define GFS_ATR_LAST		0x01

/* A name in the table, and how much of one is compared (cd.md, GFS_NameToId): 12, a whole 8.3 name. */
#define GFS_NAME_LENGTH		sizeof(((GfsDirName *)0)->fname)

/* The work area GFS_Init was given last. */
static GfsMng *_gfs = NULL;

/* A call found the drive's door open: from then on the ones that read nothing of the disc give GFS_ERR_CDOPEN too, as
 * SGL's (cd.md, GFS_Load), and ask the drive again each time. Until then they don't ask. */
static bool _door_open = false;

/* The drive's state in the status byte (cd-block/cmd.h), without its PERI, TRANS and WAIT flags. */
#define DRIVE_STATE_MASK	0x0F

static bool
_door_check(void)
{
	cd_block_status_t status;

	_door_open = (cd_block_cmd_status_get(&status) == 0) &&
	    ((status.cd_status & DRIVE_STATE_MASK) == CD_STATUS_OPEN);

	return _door_open;
}

/* Whether a call that needs no read must give GFS_ERR_CDOPEN. */
static inline bool
_door_still_open(void)
{
	return _door_open && _door_check();
}

/* What a read that failed returns. //? The error of a sector that can't be read isn't measured. */
static int32_t
_read_error(void)
{
	return _door_check() ? GFS_ERR_CDOPEN : GFS_ERR_CDRD;
}

/* A place for one more open file, as many as GFS_Init's number (cd.md, GFS_Init), or NULL. */
static GfsFile *
_place_free(void)
{
	if (_gfs->svr.nfile >= _gfs->openmax) {
		return NULL;
	}

	for (int32_t i = 0; i < _gfs->openmax; i++) {
		if (!_gfs->file[i].used) {
			return &_gfs->file[i];
		}
	}

	return NULL;
}

static CdcFile *
_record(const GfsDirTbl *table, int32_t place)
{
	return (table->type == GFS_DIR_NAME) ? &table->dir.dir_n[place].dirrec : &table->dir.dir_i[place].dirrec;
}

/* The record of place id of the folder in use, or NULL when there is none. */
static const CdcFile *
_file(int32_t id)
{
	if ((_gfs == NULL) || (id < 0) || (id >= _gfs->curdir.nfile)) {
		return NULL;
	}

	return _record(&_gfs->curdir.dirtbl, id);
}

/* The bytes of a folder's record are its sectors', and a file's its own. */
static int32_t
_sectors(const CdcFile *file)
{
	return (int32_t)(((uint32_t)file->size + (CDFS_SECTOR_SIZE - 1)) / CDFS_SECTOR_SIZE);
}

static void
_dir_entry(cdfs_filelist_t *filelist __unused, const cdfs_filelist_entry_t *entry, void *args)
{
	GfsDirMng * const dir = args;

	/* Past the table's room the folder's other entries are left out (cd.md, GFS_Init: 3 with room for 3). */
	if (dir->nfile >= dir->dirtbl.ndir) {
		return;
	}

	CdcFile * const record = _record(&dir->dirtbl, dir->nfile);

	/* unit, gap and fn were 0 (cd.md). //? Interleaved files, and a file number other than 0, aren't measured:
	 * Janus's walk takes none. */
	*record = (CdcFile){
		.fad = (int32_t)entry->starting_fad,
		.size = (int32_t)entry->size,
		.atr = (entry->type == CDFS_ENTRY_TYPE_DIRECTORY) ? GFS_ATR_FOLDER : 0
	};

	if (dir->dirtbl.type == GFS_DIR_NAME) {
		char * const name = (char *)dir->dirtbl.dir.dir_n[dir->nfile].fname;
		const size_t length = strnlen(entry->name, GFS_NAME_LENGTH);

		/* Zeros after a short name; a longer one is cut. */
		(void)memset(name, '\0', GFS_NAME_LENGTH);
		(void)memcpy(name, entry->name, length);
	}

	dir->nfile++;
}

/* A folder read into the table, its entries counted; folder NULL is the root. */
static void
_dir_read(GfsDirMng *dir, const cdfs_filelist_entry_t *folder)
{
	/* The walk asks for a list and leaves it alone: the entries go to the table. */
	static cdfs_filelist_entry_t none;
	cdfs_filelist_t filelist;

	dir->nfile = 0;
	cdfs_filelist_init(&filelist, &none, 1);
	cdfs_filelist_walk_all(&filelist, folder, _dir_entry, dir);

	if (dir->nfile > 0) {
		/* //? Whether this bit is GFS's or the disc image's isn't measured (cd.md, GFS_GetDirInfo): GFS's here, so
		 * every disc has it. */
		_record(&dir->dirtbl, dir->nfile - 1)->atr |= GFS_ATR_LAST;
	}
}

int32_t
GFS_Init(int32_t openmax, void *work, GfsDirTbl *table)
{
	if ((openmax < 1) || (openmax > GFS_OPEN_MAX)) {
		return GFS_ERR_OPENMAX;
	}

	if (((uintptr_t)work % GFS_WORK_ALIGN) != 0) {
		return GFS_ERR_ALIGN;
	}

	/* Only if nothing has, as open() does it (libc/sys/file.c, #394): it empties the CD block's partitions.
	 * //? The error of a drive that doesn't answer, or has no disc, isn't measured. */
	if (!cd_block_initialized() && (cd_block_init() != 0)) {
		return _read_error();
	}

	if (_door_check()) {
		return GFS_ERR_CDOPEN;
	}

	GfsMng * const gfs = work;

	(void)memset(gfs, 0, GFS_WORK_SIZE((uint32_t)openmax));
	gfs->openmax = openmax;
	gfs->curdir.dirtbl = *table;

	cdfs_init();
	_dir_read(&gfs->curdir, NULL);
	_gfs = gfs;

	return gfs->curdir.nfile;
}

int32_t
GFS_NameToId(int8_t *name)
{
	if (_door_still_open()) {
		return GFS_ERR_CDOPEN;
	}

	/* //? Before GFS_Init isn't measured: no folder, so no such name. */
	if (_gfs == NULL) {
		return GFS_ERR_NEXIST;
	}

	if (_gfs->curdir.dirtbl.type != GFS_DIR_NAME) {
		return GFS_ERR_NONAME;
	}

	for (int32_t i = 0; i < _gfs->curdir.nfile; i++) {
		/* The first 12 characters, with their case (cd.md: "ABCDEFGH.BIN;1" is found, "a5000.bin" isn't). */
		if (strncmp((const char *)_gfs->curdir.dirtbl.dir.dir_n[i].fname, (const char *)name,
		    GFS_NAME_LENGTH) == 0) {
			return i;
		}
	}

	return GFS_ERR_NEXIST;
}

/* What the record's atr 1 on the last entry is for (cd.md, GFS_GetDirInfo, GFS_SetDir): the end of a table. A GfsDirTbl
 * has no count of its own, and GFS_SetDir must know how many entries a table it is given holds: the entry past DIR1's
 * five isn't there (GFS_GetDirInfo(5) is GFS_ERR_FID), and every one of a table never read is, all 24 (its
 * GFS_GetDirInfo(0), GFS_Load(2) and GFS_Open(2) all answer). So the places go up to the first entry with the bit, or
 * to the table's ndir with none. //? That SGL counts so isn't measured apart: it is what gives gfs.txt's and gfs2.txt's
 * answers. */
static int32_t
_dir_count(const GfsDirTbl *table)
{
	for (int32_t i = 0; i < table->ndir; i++) {
		if ((_record(table, i)->atr & GFS_ATR_LAST) != 0) {
			return i + 1;
		}
	}

	return table->ndir;
}

int32_t
GFS_LoadDir(int32_t id, GfsDirTbl *table)
{
	const CdcFile * const file = _file(id);

	if (file == NULL) {
		return GFS_ERR_FID;
	}

	if ((file->atr & GFS_ATR_FOLDER) == 0) {
		return GFS_ERR_DIR;
	}

	/* The walk reads the folder from its first sector and takes its length from its own record. A copy of its place:
	 * the table may be the one in use, which the walk writes over. */
	const cdfs_filelist_entry_t folder = {
		.type = CDFS_ENTRY_TYPE_DIRECTORY,
		.starting_fad = (fad_t)file->fad,
		.size = (size_t)file->size
	};
	GfsDirMng dir = { .dirtbl = *table };

	_dir_read(&dir, &folder);

	/* Read into the table in use, the folder in use changes with the call (cd.md, GFS_LoadDir: from DIRBIG's 92
	 * entries to the root's 16, F050.BIN, at place 52, isn't found before any GFS_SetDir). */
	if (table->dir.dir_i == _gfs->curdir.dirtbl.dir.dir_i) {
		_gfs->curdir.nfile = dir.nfile;
	}

	return dir.nfile;
}

int32_t
GFS_SetDir(GfsDirTbl *table)
{
	/* //? Before GFS_Init isn't measured: there is no work area to keep the folder in. What it holds isn't checked
	 * (cd.md): 0 for any table. */
	if (_gfs != NULL) {
		_gfs->curdir.dirtbl = *table;
		_gfs->curdir.nfile = _dir_count(table);
	}

	return GFS_ERR_OK;
}

int32_t
GFS_GetDirInfo(int32_t id, GfsDirId *info)
{
	const CdcFile * const file = _file(id);

	if (file == NULL) {
		return GFS_ERR_FID;
	}

	info->dirrec = *file;

	return GFS_ERR_OK;
}

int32_t
GFS_Load(int32_t id, int32_t offset, void *buffer, int32_t size)
{
	const CdcFile * const file = _file(id);

	if (file == NULL) {
		return GFS_ERR_FID;
	}

	if (_door_still_open()) {
		return GFS_ERR_CDOPEN;
	}

	/* It takes a file's place while it works (cd.md, GFS_Init). */
	if (_place_free() == NULL) {
		return GFS_ERR_NOHNDL;
	}

	if ((offset < 0) || (offset > _sectors(file))) {
		/* SGL exception: this error, alone, leaves one more file counted as open until GFS_Init is called again
		 * (cd.md, GFS_Init: 3 at once after it with 4 in GFS_Init, #948). */
		_gfs->svr.nfile++;

		return GFS_ERR_OFS;
	}

	/* What is left of the file from there: below 0 only at the end of one whose last sector isn't full. */
	const int32_t left = file->size - (offset * (int32_t)CDFS_SECTOR_SIZE);
	const int32_t length = (size < left) ? size : left;

	/* //? A size below 0 isn't measured: nothing is read. */
	if (length <= 0) {
		return 0;
	}

	/* A buffer at an address that isn't a multiple of 4 is an address error inside SGL's (cd.md): Janus's read takes
	 * any. */
	if (cd_block_sectors_read((fad_t)(file->fad + offset), buffer, (uint32_t)length) != 0) {
		return _read_error();
	}

	return length;
}

GfsHn
GFS_Open(int32_t id)
{
	const CdcFile * const file = _file(id);

	if ((file == NULL) || _door_still_open()) {
		return NULL;
	}

	GfsFile * const open = _place_free();

	if (open == NULL) {
		return NULL;
	}

	(void)memset(open, 0, sizeof(*open));
	open->used = true;
	open->flow.finfo.fid = id;
	open->flow.finfo.finfo = *file;
	open->flow.finfo.sctsz = CDFS_SECTOR_SIZE;
	open->flow.finfo.nsct = _sectors(file);

	/* The last sector's bytes: a whole sector for a whole number of them, an empty file's too (cd.md,
	 * GFS_GetFileSize). */
	const int32_t rest = file->size % (int32_t)CDFS_SECTOR_SIZE;

	open->flow.finfo.lstrm = (rest != 0) ? rest : (int32_t)CDFS_SECTOR_SIZE;
	_gfs->svr.nfile++;

	return open;
}

void
GFS_Close(GfsHn handle)
{
	/* //? No handle isn't measured: nothing. */
	if ((handle == NULL) || (_gfs == NULL)) {
		return;
	}

	/* SGL exception: a file closed twice counts twice, so one more can be open after it (cd.md, GFS_Close: 4 at once
	 * with 4 in GFS_Init). The count goes down whether the file was open or not, below 0 too; GFS_Open still finds
	 * no more places than GFS_Init's number. */
	handle->used = false;
	_gfs->svr.nfile--;
}

void
GFS_GetFileSize(GfsHn handle, int32_t *sector_size, int32_t *sectors, int32_t *last_size)
{
	if (handle == NULL) {
		return;
	}

	/* Any of them can be NULL (cd.md). */
	if (sector_size != NULL) {
		*sector_size = handle->flow.finfo.sctsz;
	}

	if (sectors != NULL) {
		*sectors = handle->flow.finfo.nsct;
	}

	if (last_size != NULL) {
		*last_size = handle->flow.finfo.lstrm;
	}
}

void
GFS_GetFileInfo(GfsHn handle, int32_t *id, int32_t *file_number, int32_t *size, int32_t *attribute)
{
	if (handle == NULL) {
		return;
	}

	const GfsFinfo * const file = &handle->flow.finfo;

	/* Any of them can be NULL (cd.md). */
	if (id != NULL) {
		*id = file->fid;
	}

	if (file_number != NULL) {
		*file_number = file->finfo.fn;
	}

	if (size != NULL) {
		*size = file->finfo.size;
	}

	if (attribute != NULL) {
		*attribute = file->finfo.atr;
	}
}

int32_t
GFS_ByteToSct(GfsHn handle, int32_t bytes)
{
	/* Rounded up, as a 32-bit number without a sign (cd.md: -2048 gives 2097151). */
	const uint32_t sector = (uint32_t)handle->flow.finfo.sctsz;

	return (int32_t)(((uint32_t)bytes + (sector - 1)) / sector);
}

int32_t
GFS_Tell(GfsHn handle)
{
	if (_door_still_open()) {
		return GFS_ERR_CDOPEN;
	}

	return handle->flow.sct;
}

bool
GFS_IsEof(GfsHn handle)
{
	return (handle->flow.sct == handle->flow.finfo.nsct);
}

int32_t
GFS_Seek(GfsHn handle, int32_t offset, int32_t origin)
{
	int32_t from;

	switch (origin) {
	case GFS_SEEK_SET:
		from = 0;
		break;
	case GFS_SEEK_CUR:
		from = handle->flow.sct;
		break;
	case GFS_SEEK_END:
		from = handle->flow.finfo.nsct;
		break;
	default:
		return GFS_ERR_ORG;
	}

	/* From the start to the end, both in; the place stays after an error (cd.md). In 64 bits, so no offset wraps
	 * back into the file. */
	const int64_t place = (int64_t)from + offset;

	if ((place < 0) || (place > handle->flow.finfo.nsct)) {
		return GFS_ERR_SEEK;
	}

	handle->flow.sct = (int32_t)place;

	return handle->flow.sct;
}

int32_t
GFS_Fread(GfsHn handle, int32_t sectors, void *buffer, int32_t size)
{
	GfsFlow * const flow = &handle->flow;
	const int32_t sectors_left = flow->finfo.nsct - flow->sct;
	/* //? A number of sectors below 0 isn't measured: none. */
	const int32_t taken = (sectors <= 0) ? 0 : ((sectors < sectors_left) ? sectors : sectors_left);

	if (taken == 0) {
		return 0;
	}

	/* The bytes those sectors hold: the last one of the file only its own. */
	const int32_t held = (taken == sectors_left) ?
	    (((taken - 1) * flow->finfo.sctsz) + flow->finfo.lstrm) : (taken * flow->finfo.sctsz);
	const int32_t length = (size < held) ? size : held;

	/* A buffer at an address that isn't a multiple of 4 is an address error inside SGL's (cd.md): Janus's read takes
	 * any. //? After a read that fails the place stays. //? A size of 0 or below isn't either:
	 * nothing is written, and the place moves on by the sectors, as it does for any size. */
	if ((length > 0) &&
	    (cd_block_ahead_read((fad_t)(flow->finfo.finfo.fad + flow->sct), 0, buffer, (uint32_t)length, NULL,
	    (uint32_t)(sectors_left - taken)) != 0)) {
		return _read_error();
	}

	/* On by the sectors, however many bytes were asked for (cd.md: 2 sectors with a size of 3000 moved on 2). */
	flow->sct += taken;

	return (length > 0) ? length : 0;
}
