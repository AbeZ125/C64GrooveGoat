//
// C64 GrooveGoat - export of a song to SID-Wizard, the tracker that runs on the C64 itself
//
// SID-Wizard (by Hermit, https://csdb.dk/release/?id=262561) loads its tunes from .swm files (one SID, three
// tracks) and .sws files (two SIDs, six tracks). This writes the song in memory as one of those, so it can be
// loaded and edited on a real C64 or in VICE. The conversion of the instruments, tables and patterns follows
// sng2swm by Conrad/Samar and Hermit (SID-Wizard 1.97, "WTF licence"), with these differences:
//  - the table pointer commands (8xx, 9xx, Axx) are carried over: the program they point to is added to the
//    instrument that plays it (a SID-Wizard instrument owns its tables, a GoatTracker table is shared)
//  - an orderlist repeat (R1..RF) plays the pattern once more than the number, as in the GoatTracker player,
//    and the restart position follows the entries a repeat adds
//  - the hard restart ADSR and the speed multiplier are the song's, not fixed
// No files in here, only bytes.
//

#ifndef GSIDWIZ_H
#define GSIDWIZ_H

#include "gcommon.h"

// The limits of the SWGG editor (SID-Wizard-GG sources/SWM-spec.src; stock SID-Wizard 1.97 in brackets)
#define SWIZ_MAXSUBTUNES 2               // the SWGG editor (stock SID-Wizard: 8)
#define SWIZ_MAXPATTERNS 88              // the SWGG editor (stock SID-Wizard: 100)
#define SWIZ_MAXINSTR 24                 // the SWGG editor (stock SID-Wizard: 36)
#define SWIZ_MAXSEQ 126                  // entries of a track's orderlist (sequence)
#define SWIZ_MAXINSTRSIZE 128            // bytes of one instrument: parameters, tables (without the name)
#define SWIZ_MAXPATTSIZE 250             // bytes of one packed pattern

// Things that do not come through the same way (bit mask of info->warnings)
#define SWIZ_W_WAVECMDS 0x001            // the wavetable runs pattern commands (SID-Wizard's has none)
#define SWIZ_W_SILENTWAVE 0x002          // the wavetable selects a waveform below $10 ($E0..$EF)
#define SWIZ_W_FILTERCTRL 0x004          // Bxy (filter control): SID-Wizard sets the resonance only
#define SWIZ_W_TABLEPTR 0x008            // a table pointer command whose instrument is not known
#define SWIZ_W_INSTRSIZE 0x010           // an instrument is bigger than the editor takes
#define SWIZ_W_PATTSIZE 0x020            // a pattern has more data than the editor takes: commands left out
#define SWIZ_W_SEQLEN 0x040              // an orderlist is longer than the editor takes: cut
#define SWIZ_W_SUBTUNES 0x080            // more subtunes than the editor takes: only the first ones
#define SWIZ_W_HIGHNOTE 0x100            // an absolute B-7 in the wavetable is a semitone lower

typedef struct
{
  const unsigned char (*order)[MAX_CHN][MAX_SONGLEN+2];   // all subtunes: songorder
  const int (*songlen)[MAX_CHN];
  int songs;                             // subtunes in use
  int channels;                          // 3 (.swm) or 6 (.sws)
  const unsigned char (*pattern)[MAX_PATTROWS*4+4];
  const int *pattlen;
  int patterns;                          // patterns in use (0 .. patterns-1)
  const INSTR *instr;                    // MAX_INSTR entries (entry 0 is not used)
  int instruments;                       // highest instrument in use
  const unsigned char *ltable, *rtable;  // the four table pairs, MAX_TABLES * MAX_TABLELEN each
  int multiplier;                        // player calls per frame (0 = every second frame)
  unsigned adparam;                      // hard restart AD (high byte) and SR (low byte)
  const char *name, *author;
} SWIZIN;

typedef struct
{
  int size;                              // bytes written, 0 on failure
  int warnings;                          // SWIZ_W_...
  int instruments, patterns, songs;      // how many of each were written
  char error[160];                       // why it failed, "" if it did not
} SWIZINFO;

#define SWIZ_MAXFILE 65536               // always enough for one tune

// Writes the song as a .swm (3 channels) or .sws (6 channels) file image into out.
// Returns the size, or 0 if it failed (info->error says why).
int sidwizard_song(unsigned char *out, int outsize, const SWIZIN *in, SWIZINFO *info);

// A plain language list of the warnings, "" if there are none
int sidwizard_instrument(unsigned char *out, int outsize, const SWIZIN *in, int ins, SWIZINFO *info);
void sidwizard_warningtext(char *buf, int size, int warnings);

// The extension the file needs for this many channels: ".swm", ".sws", or NULL if SID-Wizard has no format for it
const char *sidwizard_extension(int channels);

#endif
