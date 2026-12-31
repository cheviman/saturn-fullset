/**
 *    Name:         pcm_stream.h
 *    Description:  satasset's pcmfile format (#1265): any audio file into the file of samples codec/stream.h plays from
 *                  the disc with nothing to decode.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_PCM_STREAM_H
#define SATASSET_PCM_STREAM_H

// The format's name on satasset's command line.
#define PCM_STREAM_FORMAT "pcmfile"

// satasset's main for the pcmfile format, with satasset's own arguments (argv[1] is PCM_STREAM_FORMAT): returns the
// process's exit code, 0 written, 1 the input could not be converted, 2 a usage error.
int pcm_stream_main(int argc, char **argv);

#endif
