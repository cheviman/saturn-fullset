/**
 *    Name:         tls_test.h
 *    Description:  The thread-local storage test disc (#48): the values its thread-local variables take and where
 *                  it leaves what each SH-2 saw of them. The one source for main.c and sdk/tests/tls.py, which
 *                  reads it.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef TLS_TEST_H
#define TLS_TEST_H

// The values. TLS_TDATA_INIT is the initialized thread-local's value in .tdata, the template each CPU's block is
// copied from (janus.x); the uninitialized one is in .tbss, zero in the template. Each CPU writes its own values
// to both, and errno gets one from a picolibc call on each: strtol of a number past LONG_MAX sets ERANGE (C11
// 7.22.1.4p8), strtol with base 1 sets EINVAL (POSIX's strtol: "The value of base is not supported").
#define TLS_TDATA_INIT			0x1234ABCD
#define TLS_MASTER_TDATA		0xAAAA5555
#define TLS_MASTER_TBSS			0x0BADF00D
#define TLS_SLAVE_TDATA			0xCCCC3333
#define TLS_SLAVE_TBSS			0x5EEDF00D
#define TLS_MASTER_STRTOL_TEXT		"99999999999"
#define TLS_SLAVE_STRTOL_TEXT		"1"
#define TLS_SLAVE_STRTOL_BASE		1

// The order: the master reads its block, writes its values and calls strtol; then the slave starts, reads its
// block (which must be the template's, whatever the master wrote to its own), writes its values and calls strtol;
// then the master reads its block again (which must hold its own values, whatever the slave wrote).

// The record, 32-bit words in VDP2 VRAM from TLS_RECORD_OFFSET, as frt_perf's: VRAM the program's planes don't
// use, which the emulator dumps (framecheck.py's vdp2-vram.bin).
//	TLS_W_MASTER_TLS	__master_tls, the master's block (janus.x)
//	TLS_W_SLAVE_TLS		__slave_tls, the slave's block
//	TLS_W_TLS_SIZE		__tls_size, a block's size
//	TLS_W_TCB_OFFSET	__sh32_tls_tcb_offset: GBR is the block less this
//	TLS_W_M_GBR		the master's GBR (cpu_reg_gbr_get)
//	TLS_W_M_TDATA_ADDR	the master's address of the initialized thread-local
//	TLS_W_M_TBSS_ADDR	the master's address of the uninitialized one
//	TLS_W_M_ERRNO_ADDR	the master's &errno
//	TLS_W_M_TDATA_START	the initialized thread-local as the master first reads it
//	TLS_W_M_TBSS_START	the uninitialized one, the same
//	TLS_W_M_ERRNO_START	errno, the same
//	TLS_W_M_ERRNO_STRTOL	errno after the master's strtol
//	TLS_W_S_GBR		the same eight for the slave, from its GBR on
//	TLS_W_S_TDATA_ADDR
//	TLS_W_S_TBSS_ADDR
//	TLS_W_S_ERRNO_ADDR
//	TLS_W_S_TDATA_START
//	TLS_W_S_TBSS_START
//	TLS_W_S_ERRNO_START
//	TLS_W_S_ERRNO_STRTOL
//	TLS_W_M_TDATA_END	the master's three after the slave ran
//	TLS_W_M_TBSS_END
//	TLS_W_M_ERRNO_END
//	TLS_W_DONE		TLS_DONE, written last: a record without it is a program that never got there
#define TLS_RECORD_OFFSET		0x7FE00
#define TLS_W_MASTER_TLS		0
#define TLS_W_SLAVE_TLS			1
#define TLS_W_TLS_SIZE			2
#define TLS_W_TCB_OFFSET		3
#define TLS_W_M_GBR			4
#define TLS_W_M_TDATA_ADDR		5
#define TLS_W_M_TBSS_ADDR		6
#define TLS_W_M_ERRNO_ADDR		7
#define TLS_W_M_TDATA_START		8
#define TLS_W_M_TBSS_START		9
#define TLS_W_M_ERRNO_START		10
#define TLS_W_M_ERRNO_STRTOL		11
#define TLS_W_S_GBR			12
#define TLS_W_S_TDATA_ADDR		13
#define TLS_W_S_TBSS_ADDR		14
#define TLS_W_S_ERRNO_ADDR		15
#define TLS_W_S_TDATA_START		16
#define TLS_W_S_TBSS_START		17
#define TLS_W_S_ERRNO_START		18
#define TLS_W_S_ERRNO_STRTOL		19
#define TLS_W_M_TDATA_END		20
#define TLS_W_M_TBSS_END		21
#define TLS_W_M_ERRNO_END		22
#define TLS_W_DONE			23
#define TLS_RECORD_WORDS		24
#define TLS_DONE			0x544C5321	// "TLS!"

#endif /* !TLS_TEST_H */
