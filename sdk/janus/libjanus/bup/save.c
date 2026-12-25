/**
 *    Name:         save.c
 *    Description:  The save API: the BIOS's backup library behind a checked, started-once, device-choosing front.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     24-12-2026 (0.2.0: save_end, #1027);
 *                  29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>
#include <smpc/rtc.h>

#include "save.h"

static bool _started;
static bup_devices_t _devices;

// bup_init turns the BIOS's own table (a number from 1, 0 for none) into bup_device_t's -1 for none: bup.c
// has the measurement that fixed its old device-- (#35).
static bool _config_connected(const bup_config_t *config)
{
	return config->device != (bup_device_t)-1;
}

static save_status_t _device_check(save_device_t device)
{
	if ((unsigned)device >= SAVE_DEVICE_COUNT)
		return SAVE_BAD_DEVICE;
	if (!_started)
		return SAVE_NOT_STARTED;
	if (!save_connected(device))
		return SAVE_NOT_CONNECTED;
	return SAVE_OK;
}

static save_status_t _device_state(save_device_t device, bup_stat_t *stat)
{
	const save_status_t status = _device_check(device);
	if (status != SAVE_OK)
		return status;
	return (save_status_t)bup_status((bup_device_t)device, 0, stat);
}

// Which characters a name or a comment may hold: every byte from 0x01 to 0xFF. Measured on the native emulator
// with the BIOS 1.01a (sdk/tests/save's sweep, 29-11-2026): a file named "CH" then each byte value, with "C" then
// the same byte as its comment, was written straight through bup_write, and for all 255 the write gave
// BUP_OK and the directory gave the name and the comment back byte for byte. A 0 ends the text, so the checks
// below are only of length.
//? how the BIOS's memory manager shows the bytes outside printable ASCII is not measured: it needs the
//? manager's screens, on the console (#35's disc is left for that).

#define SAVE_YEAR_BASE 1980

save_status_t save_init(save_work_t *work)
{
	if (_started)
		return SAVE_OK;
	bup_init(work, &_devices);
	_started = true;
	return SAVE_OK;
}

// The BIOS's vector (bup.c, BUP_VECTOR_ADDRESS) still names the memory given back: nothing here goes through it until
// save_init has the BIOS write it again, since every call but save_name_check and the like asks for _started first.
void save_end(void)
{
	_started = false;
}

bool save_connected(save_device_t device)
{
	if (!_started)
		return false;
	if ((unsigned)device >= SAVE_DEVICE_COUNT)
		return false;
	return _config_connected(&_devices.configs[device]);
}

uint16_t save_partitions(save_device_t device)
{
	if (!save_connected(device))
		return 0;
	return _devices.configs[device].partition_count;
}

save_status_t save_space(save_device_t device, save_space_t *space)
{
	bup_stat_t stat;
	const save_status_t status = _device_state(device, &stat);
	if (status != SAVE_OK)
		return status;
	space->total_bytes = stat.total_size;
	space->total_blocks = stat.total_blocks;
	space->block_bytes = stat.block_size;
	space->free_bytes = stat.free_size;
	space->free_blocks = stat.free_blocks;
	return SAVE_OK;
}

save_status_t save_fits(save_device_t device, size_t bytes, uint32_t *count)
{
	const save_status_t status = _device_check(device);
	if (status != SAVE_OK)
		return status;
	bup_stat_t stat;
	const bup_status_t bup_result = bup_status((bup_device_t)device, bytes, &stat);
	if (bup_result != BUP_OK)
		return (save_status_t)bup_result;
	*count = stat.data_num;
	return SAVE_OK;
}

save_status_t save_list(save_device_t device, save_file_t *files, uint16_t capacity, uint16_t *count)
{
	bup_stat_t stat;
	const save_status_t status = _device_state(device, &stat);
	if (status != SAVE_OK)
		return status;
	const int32_t n = bup_dir((bup_device_t)device, "", capacity, files);
	*count = (uint16_t)(n < 0 ? -n : n);
	return SAVE_OK;
}

#define SAVE_FIND_BATCH 8
static save_file_t _find_batch[SAVE_FIND_BATCH];

save_status_t save_find(save_device_t device, const char *name, save_file_t *file)
{
	const save_status_t name_status = save_name_check(name);
	if (name_status != SAVE_OK)
		return name_status;

	bup_stat_t stat;
	const save_status_t state_status = _device_state(device, &stat);
	if (state_status != SAVE_OK)
		return state_status;

	// The library's directory call takes the name as a prefix: with SAVE_A_1234 and SAVE_B written, asking it
	// for "SAVE_" counted both (sdk/tests/save, BIOS 1.01a on the native emulator, 29-11-2026, internal memory
	// and both cartridges). So the batch is searched for the whole name.
	//? which of more than SAVE_FIND_BATCH matches the call gives, and so whether a name that begins more than
	//? that many others can be missed here, is not measured.
	const int32_t n = bup_dir((bup_device_t)device, name, SAVE_FIND_BATCH, _find_batch);
	const uint16_t found = (uint16_t)(n < 0 ? -n : n);
	const uint16_t limit = found < SAVE_FIND_BATCH ? found : SAVE_FIND_BATCH;
	for (uint16_t i = 0; i < limit; i++) {
		if (strcmp(_find_batch[i].filename, name) == 0) {
			*file = _find_batch[i];
			return SAVE_OK;
		}
	}
	return SAVE_NOT_FOUND;
}

save_status_t save_write(save_device_t device, const char *name, const char *comment, save_language_t language,
    const void *data, size_t bytes, bool overwrite)
{
	const save_status_t status = _device_check(device);
	if (status != SAVE_OK)
		return status;

	const save_status_t name_status = save_name_check(name);
	assert(name_status == SAVE_OK && "save_write: the name is refused by save_name_check");
	if (name_status != SAVE_OK)
		return name_status;

	const save_status_t comment_status = save_comment_check(comment);
	assert(comment_status == SAVE_OK && "save_write: the comment is refused by save_comment_check");
	if (comment_status != SAVE_OK)
		return comment_status;

	bup_stat_t stat;
	const save_status_t state_status = _device_state(device, &stat);
	if (state_status != SAVE_OK)
		return state_status;

	const smpc_time_t *bcd = smpc_rtc_time_get();
	if (bcd->year == 0)
		return SAVE_NO_CLOCK;

	smpc_time_dec_t dec;
	smpc_rtc_time_bcd_from(bcd, &dec);

	save_date_t date = {
		.year = (uint8_t)(dec.year - SAVE_YEAR_BASE),
		.month = dec.month,
		.day = dec.day,
		.hour = dec.hours,
		.minute = dec.minutes,
		.week = dec.week_day
	};

	bup_directory_t entry;
	memset(&entry, 0, sizeof(entry));
	strncpy(entry.filename, name, SAVE_NAME_MAX);
	if (comment != NULL)
		strncpy(entry.comment, comment, SAVE_COMMENT_MAX);
	entry.language = language;
	entry.date = bup_date_set(&date);
	entry.data_size = bytes;
	entry.block_size = 0;

	return (save_status_t)bup_write((bup_device_t)device, &entry, data,
	    overwrite ? BUP_WRITE_MODE_OVERWRITE : BUP_WRITE_MODE_PROTECT);
}

save_status_t save_read(save_device_t device, const char *name, void *data, size_t capacity, size_t *bytes)
{
	save_file_t entry;
	const save_status_t status = save_find(device, name, &entry);
	if (status != SAVE_OK)
		return status;

	if (bytes != NULL)
		*bytes = entry.data_size;

	if (entry.data_size > capacity)
		return SAVE_TOO_SMALL;

	return (save_status_t)bup_read((bup_device_t)device, name, data);
}

save_status_t save_verify(save_device_t device, const char *name, const void *data)
{
	const save_status_t name_status = save_name_check(name);
	if (name_status != SAVE_OK)
		return name_status;

	bup_stat_t stat;
	const save_status_t state_status = _device_state(device, &stat);
	if (state_status != SAVE_OK)
		return state_status;

	return (save_status_t)bup_verify((bup_device_t)device, name, data);
}

save_status_t save_delete(save_device_t device, const char *name)
{
	const save_status_t name_status = save_name_check(name);
	if (name_status != SAVE_OK)
		return name_status;

	bup_stat_t stat;
	const save_status_t state_status = _device_state(device, &stat);
	if (state_status != SAVE_OK)
		return state_status;

	return (save_status_t)bup_delete((bup_device_t)device, name);
}

save_status_t save_format(save_device_t device)
{
	const save_status_t status = _device_check(device);
	if (status != SAVE_OK)
		return status;

	return (save_status_t)bup_format((bup_device_t)device);
}

void save_file_date(const save_file_t *file, save_date_t *date)
{
	if (!_started) {
		memset(date, 0, sizeof(*date));
		return;
	}
	bup_date_get(file->date, date);
}

save_status_t save_name_check(const char *name)
{
	if (name == NULL || name[0] == '\0')
		return SAVE_BAD_NAME;

	size_t len = 0;
	while (len < SAVE_NAME_MAX + 1 && name[len] != '\0') {
		len++;
	}
	if (len > SAVE_NAME_MAX)
		return SAVE_BAD_NAME;

	return SAVE_OK;
}

save_status_t save_comment_check(const char *comment)
{
	if (comment == NULL)
		return SAVE_OK;

	size_t len = 0;
	while (len < SAVE_COMMENT_MAX + 1 && comment[len] != '\0') {
		len++;
	}
	if (len > SAVE_COMMENT_MAX)
		return SAVE_BAD_COMMENT;

	return SAVE_OK;
}

const char *save_status_string(save_status_t status)
{
	switch (status) {
	case SAVE_OK:
		return "ok";
	case SAVE_NOT_CONNECTED:
		return "not connected";
	case SAVE_UNFORMATTED:
		return "not formatted";
	case SAVE_WRITE_PROTECTED:
		return "write protected";
	case SAVE_NO_SPACE:
		return "no space";
	case SAVE_NOT_FOUND:
		return "not found";
	case SAVE_EXISTS:
		return "exists";
	case SAVE_NO_MATCH:
		return "no match";
	case SAVE_BROKEN:
		return "broken";
	case SAVE_NOT_STARTED:
		return "save_init not called";
	case SAVE_BAD_NAME:
		return "bad name";
	case SAVE_BAD_COMMENT:
		return "bad comment";
	case SAVE_TOO_SMALL:
		return "buffer too small";
	case SAVE_NO_CLOCK:
		return "no clock read yet";
	case SAVE_BAD_DEVICE:
		return "no such device";
	default:
		return "unknown status";
	}
}
