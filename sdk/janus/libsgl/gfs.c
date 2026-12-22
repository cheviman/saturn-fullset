/**
 *    Name:         gfs.c
 *    Description:  SGL's files of the disc by their place in a folder (#932): GFS_Init, GFS_NameToId, GFS_Load,
 *                  GFS_Open, GFS_Close and GFS_GetFileSize, from spec/sgl/cd.md
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The folder is read by Janus's walk of the ISO 9660 records (cdfs_filelist_walk_all), and a file's bytes by its
 *    cd_block_sectors_read, whole sectors in one Play. What is SGL's here is the table in the program's memory, the
 *    files' numbers, their places in the folder in use with "." at 0 and ".." at 1, and what each call returns.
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
		return GFS_ERR_CDRD;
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

int32_t
GFS_Load(int32_t id, int32_t offset, void *buffer, int32_t size)
{
	const CdcFile * const file = _file(id);

	if (file == NULL) {
		return GFS_ERR_FID;
	}

	if ((offset < 0) || (offset > _sectors(file))) {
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
	 * any. //? The error of a read that fails isn't measured. */
	if (cd_block_sectors_read((fad_t)(file->fad + offset), buffer, (uint32_t)length) != 0) {
		return GFS_ERR_CDRD;
	}

	return length;
}

/* How many files are open at once: one fewer than GFS_Init's number, 3 of 4 (cd.md).
 * //? 4 is the only number measured, and why one fewer isn't known. SaturnRingLib asks for 1 and opens a file, so 1 is
 * 1 here. */
static int32_t
_open_limit(void)
{
	return (_gfs->openmax > 1) ? (_gfs->openmax - 1) : 1;
}

GfsHn
GFS_Open(int32_t id)
{
	const CdcFile * const file = _file(id);

	if ((file == NULL) || (_gfs->svr.nfile >= _open_limit())) {
		return NULL;
	}

	for (int32_t i = 0; i < _gfs->openmax; i++) {
		GfsFile * const open = &_gfs->file[i];

		if (open->used) {
			continue;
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

	return NULL;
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
