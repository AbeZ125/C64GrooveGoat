//
// C64 GrooveGoat - export of a song to SID-Wizard (.swm / .sws), see gsidwiz.h
//

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "gsidwiz.h"

// SID-Wizard module values (SWM-spec.src, swm.h of sng2swm)
#define SW_PARAMSIZE 0x10                // instrument parameters before the tables
#define SW_NAMESIZE 8
#define SW_TABLE_JUMP 0xfe
#define SW_TABLE_END 0xff
#define SW_ARP_REL_MIN 0xe0
#define SW_NOTE 0x01                     // C-0 in the note column
#define SW_REST 0x00
#define SW_KEYON 0x7d
#define SW_KEYOFF 0x7e
#define SW_PTN_END 0xff
#define SW_PACKMIN 0x70
#define SW_PACKMAX 0x77
#define SW_LEGATO 0x3f
#define SW_SMALLFX_MIN 0x20
#define SW_SMALLFX_MAINVOL 0xa0
#define SW_SMALLFX_RESONANCE 0xf0
#define SW_FX_PORTUP 0x01
#define SW_FX_PORTDOWN 0x02
#define SW_FX_TONEPORT 0x03
#define SW_FX_WAVEREG 0x04
#define SW_FX_AD 0x05
#define SW_FX_SR 0x06
#define SW_FX_VIBRATO 0x08
#define SW_FX_WAVETBL 0x09
#define SW_FX_PULSETBL 0x0a
#define SW_FX_FILTERTBL 0x0b
#define SW_FX_CUTOFF 0x0f
#define SW_FX_TEMPO 0x10
#define SW_FX_FUNKTEMPO 0x11
#define SW_FX_TRACKTEMPO 0x13
#define SW_SEQ_TRANS 0x90
#define SW_SEQ_LOOP 0xff

// The pitch tables of SID-Wizard's player, for the slide and vibrato speeds (from sng2swm, SID-Wizard 1.2 player)
static const unsigned char exptabh[] = {
  0,0,0,0,0,0,0,0, 0,0,
  0,
  0x01,0x01,0x01, 0x01,0x01,0x01,  0x01,0x01,0x01,0x01,0x01,0x01,  0x02,0x02,0x02,0x02,0x02,0x02,
  0x02, 0x03,0x03,0x03,0x03,0x03,  0x04,0x04,0x04,0x04,0x05,0x05,  0x05,0x06,0x06,0x06,0x07, 0x07,
  0x08,0x08,0x09,0x09, 0x0a,0x0a,  0x0b,0x0c,0x0d,0x0d,0x0e, 0x0f,
  0x10,0x11,0x12, 0x13,0x14,0x15,  0x17, 0x18,0x1a,0x1b,0x1d, 0x1f,  0x20,0x22, 0x24,0x27,0x29,0x2b,
  0x2e,0x31, 0x34,0x37,0x3a, 0x3e,  0x41,0x45,0x49,0x4e,0x52,0x57,  0x5c,0x62,0x68,0x6e,0x75,0x7c,
  0x83,0x8b,0x93,0x9c,0xa5,0xaf,  0xb9,0xc4,0xd0,0xdd,0xea,0xf8,
};
static const unsigned char exptabl[] = {
  0x07,0x16,0x27,0x38,0x4b,0x5e, 0x73,0x89,0xa1,0xba,0xd4,0xf0, 0x0d,0x2c,0x4e,0x71,0x96,0xbd,
  0xe7,0x13,0x42,0x74,0xa8,0xe0, 0x1b,0x59,0x9c,0xe2,0x2c,0x7b, 0xce,0x27,0x84,0xe8,0x51,0xc0,
  0x36,0xb3,0x38,0xc4,0x59,0xf6, 0x9d,0x4e,0x09,0xd0,0xa2,0x81,
  0x6d,0x67,0x70,0x88,0xb2,0xed, 0x3a,0x9c,0x13,0xa0,0x44,0x02, 0xda,0xce,0xe0,0x11,0x64,0xda,
  0x75,0x38,0x26,0x40,0x89,0x04, 0xb4,0x9c,0xc0,0x22,0xc8,0xb4, 0xeb,0x71,0x4c,0x80,0x12,0x08,
  0x68,0x38,0x80,0x45,0x90,0x68, 0xd6,0xe3,0x98,0x00,0x24,0x10,
};
#define FREQTBH_POS 11
#define FREQTB_SIZE 96
#define EXPTRESHOLD 107
static const unsigned char vibfreq[16] = { 2,4,5,6,7,8,9,0xb,0xc,0xd,0xe,0xf,0xf,0xf,0xf,0xf };

typedef struct
{
  unsigned char p[SW_PARAMSIZE];
  unsigned char t[256];
  int tlen;
  int full;                              // the tables ran out of room
  int limit;                             // the most bytes the table being built may reach (tlen)
  char name[SW_NAMESIZE];
} SWINS;

static SWINS swins[MAX_INSTR];
static short rowof[3][MAX_INSTR][MAX_TABLELEN+1];      // the row a table pointer command goes to (-1 = none)
static unsigned char wanted[3][MAX_INSTR][MAX_TABLELEN+1];
static short startins[MAX_PATT];                       // instrument at the start of a pattern: -1 not seen, -2 differs
static unsigned char pdata[MAX_PATT][320];
static int psize[MAX_PATT];

static const SWIZIN *src;
static int warn;

static unsigned char L(int type, int idx) { return src->ltable[type * MAX_TABLELEN + idx - 1]; }
static unsigned char R(int type, int idx) { return src->rtable[type * MAX_TABLELEN + idx - 1]; }

// A slide speed of the speedtable (position pos) as SID-Wizard's slide value at the note dpitch
static int slidespeed(int pos, int dpitch)
{
  int i, sw = 0, gt;
  if (!pos) return 0;
  gt = L(STBL, pos) * 256 + R(STBL, pos);
  if (!gt) return 0;
  if (gt < 0x100)
  {
    for (i = EXPTRESHOLD - 1; i >= 0; i--)
      if (exptabh[i] <= gt) { sw = (i - dpitch) * 2; break; }
  }
  else
  {
    sw = (EXPTRESHOLD - dpitch) * 2;
    for (i = FREQTB_SIZE - 1; i >= 0; i--)
      if (exptabh[i + FREQTBH_POS] * 0x100 + exptabl[i] <= gt) { sw = ((i + EXPTRESHOLD) - dpitch) * 2; break; }
  }
  if (sw < 0) sw = 0;
  if (sw > 0xff) sw = 0xff;
  return sw;
}

// A vibrato of the speedtable (position pos) as SID-Wizard's vibrato value (amplitude, frequency)
static int vibratovalue(int pos, int dpitch)
{
  int i, amp = 0x10, freq, gtamp;
  if (!pos) return 0;
  freq = L(STBL, pos);
  gtamp = R(STBL, pos);
  if (!gtamp) return 0;
  if (freq > 0xf) freq = 0xf;
  for (i = EXPTRESHOLD - 1; i >= 0; i--)
    if (exptabh[i] <= gtamp) { amp = (i - dpitch) * 4; break; }
  if (amp < 0x10) amp = 0x10;
  if (amp > 0xff) amp = 0xff;
  return (amp & 0xf0) + vibfreq[freq];
}

static void put(SWINS *si, int v)
{
  if (si->tlen < si->limit) si->t[si->tlen++] = v;
  else si->full = 1;
}

// Pads the tables so that the next row starts a whole number of rows after base (a pointer command counts rows)
static void align(SWINS *si, int base)
{
  while ((si->tlen - base) % 3) put(si, 0);
}

// Converts the program of table type (WTBL, PTBL, FTBL) that starts at GoatTracker position start into rows of the
// instrument's tables. map tells where each converted GoatTracker row went (an offset in si->t), so a jump back
// becomes a jump in SID-Wizard; a jump elsewhere is followed and its rows added. Ends the program with an end marker.
static void convertprogram(SWINS *si, int type, int start, short *map)
{
  int idx = start, rows = 0;
  int prevwave = 0, reso = 0xf, band = 0x9, cutoff = 0xff, voices = 0x1;
  while (idx > 0 && idx <= MAX_TABLELEN && rows++ < 2 * MAX_TABLELEN)
  {
    int l = L(type, idx), r = R(type, idx), third = 0;
    if (l == 0xff)
    {
      int to = r;
      if (!to || (type == WTBL && to == idx)) break;       // stop (a jump to itself holds: the same as a stop)
      if (map[to] >= 0 && si->tlen + 4 <= si->limit)
      {
        int adr = SW_PARAMSIZE + map[to];
        if (adr < 0x80) { put(si, SW_TABLE_JUMP); put(si, adr); put(si, 0); }
        else warn |= SWIZ_W_INSTRSIZE;                     // the player cannot jump that far: it stops instead
        break;
      }
      idx = to;
      continue;
    }
    if (si->tlen + 4 > si->limit) { si->full = 1; break; }   // keep room for a row and the end marker
    map[idx] = si->tlen;
    if (type == WTBL)
    {
      if (l >= WAVECMD) { warn |= SWIZ_W_WAVECMDS; l = 0; r = 0x80; }
      else if (l >= WAVESILENT) { warn |= SWIZ_W_SILENTWAVE; l = 0; }
      else if (!l) l = prevwave;           // no change: the same waveform again (a jump here reads the waveform)
      else if (l > WAVELASTDELAY) prevwave = l;
      if (r >= 0x60 && r < 0x80) r += SW_ARP_REL_MIN - 0x60;
      else if (r >= 0x81 && r < 0xdf) r++;
      else if (r == 0xdf) warn |= SWIZ_W_HIGHNOTE;
    }
    else if (type == PTBL)
    {
      if (l >= SW_TABLE_JUMP) l = 0xfd;
    }
    else
    {
      if (!l)
      {
        // Cutoff: SID-Wizard sets passband, resonance and cutoff in one row
        l = (band << 4) | reso;
        third = 0x80 | voices;
        cutoff = r;
      }
      else if (l & 0x80)
      {
        reso = r >> 4;
        band = (l & 0xf0) >> 4;
        voices = r & 0xf;
        l = (band << 4) | reso;
        third = 0x80 | voices;
        if (idx < MAX_TABLELEN && !L(type, idx + 1))
        {
          r = R(type, idx + 1);
          cutoff = r;
          idx++;
        }
        else r = cutoff;
      }
      else
      {
        // A sweep: GoatTracker's 8-bit speed on SID-Wizard's 11-bit cutoff
        if (r <= 0x7f) r = (r * 8 <= 0x7f) ? r * 8 : 0x7f;
        else r = ((0x100 - r) * 8 < 0x80) ? 0x100 - (0x100 - r) * 8 : 0x80;
        third = 0x80 | voices;
      }
      if (l >= SW_TABLE_JUMP) l = 0xfd;
    }
    put(si, l);
    put(si, r);
    put(si, third);
    idx++;
  }
  put(si, SW_TABLE_END);
}

// Adds the programs of one table type to instrument i: its own (pointer ptr) first, then those the patterns point
// to. base is where this table type starts in si->t.
static void converttype(int i, int type, int ptr, int base)
{
  SWINS *si = &swins[i];
  short map[MAX_TABLELEN + 1];
  int pos;
  for (pos = 0; pos <= MAX_TABLELEN; pos++) map[pos] = -1;
  if (ptr) convertprogram(si, type, ptr, map);
  else put(si, SW_TABLE_END);
  for (pos = 0; pos <= MAX_TABLELEN; pos++)
  {
    if (!wanted[type][i][pos]) continue;
    if (pos && map[pos] >= 0 && !((map[pos] - base) % 3))
    {
      rowof[type][i][pos] = (map[pos] - base) / 3;
      continue;
    }
    if (si->tlen + 2 + 4 > si->limit)
    {
      si->full = 1;                                        // no room: point at the instrument's own program
      rowof[type][i][pos] = 0;
      continue;
    }
    align(swins + i, base);
    rowof[type][i][pos] = (si->tlen - base) / 3;
    if (pos) convertprogram(si, type, pos, map);
    else put(si, SW_TABLE_END);                            // 800 / 900 / A00: stop the program
  }
}

static void convertinstrument(int i)
{
  SWINS *si = &swins[i];
  const INSTR *in = &src->instr[i];
  int c, g = in->gatetimer;
  memset(si, 0, sizeof *si);
  // The editor takes SWIZ_MAXINSTRSIZE bytes; the pulse and filter tables keep room for at least their end markers
  si->limit = SWIZ_MAXINSTRSIZE - SW_PARAMSIZE - 2;
  converttype(i, WTBL, in->ptr[WTBL], 0);
  si->p[0xa] = SW_PARAMSIZE + si->tlen;
  si->limit++;
  converttype(i, PTBL, in->ptr[PTBL], si->tlen);
  si->limit++;
  si->p[0xb] = SW_PARAMSIZE + si->tlen;
  converttype(i, FTBL, in->ptr[FTBL], si->tlen);
  if (si->full || SW_PARAMSIZE + si->tlen > SWIZ_MAXINSTRSIZE) warn |= SWIZ_W_INSTRSIZE;

  // Flags: hard restart timer (none if bit 7 of the gate timer), 1st frame waveform, vibrato type "normal"
  si->p[0] = ((g & 0x80) ? 0 : ((g & 0x3f) > 2 ? 2 : (g & 0x3f))) | (in->firstwave ? 0x08 : 0) | 0x10;
  si->p[1] = (src->adparam >> 8) & 0xff;
  si->p[2] = src->adparam & 0xff;
  si->p[3] = in->ad;
  si->p[4] = in->sr;
  si->p[5] = in->ptr[STBL] ? vibratovalue(in->ptr[STBL], 0x5f / 2) : 0;
  si->p[6] = in->vibdelay;
  si->p[7] = 0x80;                       // pulse and filter tables run every frame, as GoatTracker's
  si->p[8] = 1;                          // default chord (GoatTracker has none)
  si->p[0xf] = in->firstwave;
  for (c = 0; c < SW_NAMESIZE; c++) si->name[c] = in->name[c] ? toupper((unsigned char)in->name[c]) : ' ';
  for (c = 0; c < SW_NAMESIZE; c++) if (!in->name[c]) { for (; c < SW_NAMESIZE; c++) si->name[c] = ' '; break; }
}

// The instrument at the start of each pattern, from the orderlists (twice round, for the loop)
static void findstartinstruments(void)
{
  int s, c, p, i, pass, rep;
  for (p = 0; p < MAX_PATT; p++) startins[p] = -1;
  for (s = 0; s < src->songs; s++)
  {
    for (c = 0; c < src->channels; c++)
    {
      int cur = 0, len = src->songlen[s][c], from = 0;
      const unsigned char *o = src->order[s][c];
      for (pass = 0; pass < 2; pass++)
      {
        rep = 0;
        for (i = from; i < len; i++)
        {
          int e = o[i], r;
          if (e >= TRANSDOWN) continue;
          if (e >= REPEAT) { rep = e - REPEAT; continue; }
          if (e >= src->patterns) { rep = 0; continue; }
          for (r = 0; r <= rep; r++)
          {
            int row;
            if (startins[e] == -1) startins[e] = cur;
            else if (startins[e] != cur) startins[e] = -2;
            for (row = 0; row < src->pattlen[e]; row++)
              if (src->pattern[e][row * 4 + 1]) cur = src->pattern[e][row * 4 + 1];
          }
          rep = 0;
        }
        from = o[len + 1] < len ? o[len + 1] : 0;
      }
    }
  }
}

// The table pointer commands of the patterns, for the instrument that plays them
static void findtablepointers(void)
{
  int p, row;
  for (p = 0; p < src->patterns; p++)
  {
    int ins = startins[p] > 0 ? startins[p] : 0;
    for (row = 0; row < src->pattlen[p]; row++)
    {
      const unsigned char *d = src->pattern[p] + row * 4;
      int type = -1;
      if (d[1]) ins = d[1];
      if (d[2] == CMD_SETWAVEPTR) type = WTBL;
      if (d[2] == CMD_SETPULSEPTR) type = PTBL;
      if (d[2] == CMD_SETFILTERPTR) type = FTBL;
      if (type < 0) continue;
      if (ins > 0 && ins <= src->instruments) wanted[type][ins][d[3]] = 1;
    }
  }
}

// One pattern as SID-Wizard's row data (not packed yet); returns its size
static int convertpattern(int p, unsigned char *out)
{
  int row, n = 0, rows = src->pattlen[p];
  int dpitch = 0x5f / 2, previns = 0, prevfx = 0, prevval = 0;
  int ins = startins[p] > 0 ? startins[p] : 0;
  for (row = 0; row < rows; row++)
  {
    const unsigned char *d = src->pattern[p] + row * 4;
    int note = d[0], gins = d[1], fx = d[2], val = d[3];
    int swnote, swins = 0, swfx = 0, swval = 0;
    if (note == REST) swnote = SW_REST;
    else if (note == KEYOFF) swnote = SW_KEYOFF;
    else if (note == KEYON) swnote = SW_KEYON;
    else if (note >= FIRSTNOTE && note <= LASTNOTE)
    {
      swnote = dpitch = note - FIRSTNOTE + SW_NOTE;
      prevfx = prevval = 0;
    }
    else swnote = SW_REST;
    if (gins) ins = gins;

    if (n < SWIZ_MAXPATTSIZE)
    {
      if (gins && gins <= SWIZ_MAXINSTR && gins != previns) { swins = previns = gins; swnote |= 0x80; }

      // GoatTracker's continuous commands become SID-Wizard's one-shot ones
      switch (fx)
      {
        case CMD_DONOTHING:
          if (prevfx == SW_FX_PORTUP || prevfx == SW_FX_PORTDOWN || prevfx == SW_FX_VIBRATO) { swfx = prevfx; swval = 0; }
          break;
        case CMD_PORTAUP:
          if (val) { swfx = SW_FX_PORTUP; swval = slidespeed(val, dpitch); }
          break;
        case CMD_PORTADOWN:
          if (val) { swfx = SW_FX_PORTDOWN; swval = slidespeed(val, dpitch); }
          break;
        case CMD_TONEPORTA:
          if (val) { swfx = SW_FX_TONEPORT; swval = slidespeed(val, dpitch); }
          else { swins = SW_LEGATO; swnote |= 0x80; }
          break;
        case CMD_VIBRATO:
          swfx = SW_FX_VIBRATO; swval = vibratovalue(val, dpitch);
          break;
      }
      if (swfx == prevfx && swval == prevval) swfx = swval = 0;
      else { prevfx = swfx; prevval = swval; }

      switch (fx)
      {
        case CMD_SETAD: swfx = SW_FX_AD; swval = val; break;
        case CMD_SETSR: swfx = SW_FX_SR; swval = val; break;
        case CMD_SETWAVE: swfx = SW_FX_WAVEREG; swval = val; break;
        case CMD_SETWAVEPTR:
        case CMD_SETPULSEPTR:
        case CMD_SETFILTERPTR:
        {
          int type = fx == CMD_SETWAVEPTR ? WTBL : (fx == CMD_SETPULSEPTR ? PTBL : FTBL);
          if (ins > 0 && ins <= src->instruments && rowof[type][ins][val] >= 0)
          {
            swfx = type == WTBL ? SW_FX_WAVETBL : (type == PTBL ? SW_FX_PULSETBL : SW_FX_FILTERTBL);
            swval = rowof[type][ins][val];
          }
          else warn |= SWIZ_W_TABLEPTR;
          break;
        }
        case CMD_SETFILTERCTRL: swfx = SW_SMALLFX_RESONANCE | (val >> 4); warn |= SWIZ_W_FILTERCTRL; break;
        case CMD_SETFILTERCUTOFF: swfx = SW_FX_CUTOFF; swval = val; break;
        case CMD_SETMASTERVOL: swfx = SW_SMALLFX_MAINVOL | (val & 0xf); break;
        case CMD_FUNKTEMPO:
          swfx = SW_FX_FUNKTEMPO;
          swval = val ? (L(STBL, val) & 0xf) * 16 + (R(STBL, val) & 0xf) : 0;
          break;
        case CMD_SETTEMPO:
          if (!(val & 0x80)) { swfx = SW_FX_TEMPO; swval = val; }
          else { swfx = SW_FX_TRACKTEMPO; swval = val & 0x7f; }
          break;
      }
      if (swfx) { swins |= 0x80; swnote |= 0x80; }
    }
    else warn |= SWIZ_W_PATTSIZE;

    out[n++] = swnote;
    if (swnote & 0x80) out[n++] = swins;
    if (swins & 0x80) out[n++] = swfx;
    if (swfx > 0 && swfx < SW_SMALLFX_MIN) out[n++] = swval;
  }
  out[n++] = SW_PTN_END;
  return n;
}

// Writes a pattern the way SID-Wizard's packer does: runs of empty rows become $70..$77 after a $00, the end marker
// becomes the size, then the number of rows
static int writepattern(unsigned char *out, const unsigned char *d, int size, int rows)
{
  int j, n = 0;
  for (j = 0; j < size; j++)
  {
    int v = d[j];
    if (!v && j && !d[j - 1])
    {
      int count = SW_PACKMIN - 1;
      while (d[j + 1] == 0 && count < SW_PACKMAX) { count++; j++; }
      v = count == SW_PACKMIN - 1 ? 0 : count;
    }
    out[n++] = v;
  }
  out[n - 1] = size;
  out[n++] = rows;
  return n;
}

// One orderlist as a SID-Wizard sequence: pattern numbers count from 1, a repeat writes the pattern again, the
// transposes move to $80..$9F, then $FF and the restart position
static int writesequence(unsigned char *out, const unsigned char *o, int len)
{
  int i, k, n = 0, at[MAX_SONGLEN + 2];
  int restart = o[len + 1];
  for (i = 0; i < len; i++)
  {
    int e = o[i];
    at[i] = n;
    if (n >= SWIZ_MAXSEQ - 2) { warn |= SWIZ_W_SEQLEN; break; }
    if (e >= TRANSDOWN) out[n++] = e - (TRANSUP - SW_SEQ_TRANS);
    else if (e >= REPEAT)
    {
      if (i + 1 < len && o[i + 1] < REPEAT)
        for (k = 0; k < e - REPEAT && n < SWIZ_MAXSEQ - 3; k++) out[n++] = o[i + 1] + 1;
    }
    else out[n++] = e + 1;
  }
  for (; i <= len; i++) at[i] = n;
  out[n++] = SW_SEQ_LOOP;
  out[n] = (restart < len && at[restart] < n - 1) ? at[restart] : 0;
  n++;
  out[n] = n;
  return n + 1;
}

const char *sidwizard_extension(int channels)
{
  if (channels == 3) return ".swm";
  if (channels == 6) return ".sws";
  return NULL;
}

int sidwizard_song(unsigned char *out, int outsize, const SWIZIN *in, SWIZINFO *info)
{
  int i, c, s, n = 0, songs, stereo;
  memset(info, 0, sizeof *info);
  src = in;
  warn = 0;
  if (in->channels != 3 && in->channels != 6)
  {
    snprintf(info->error, sizeof info->error, "SID-Wizard plays 1 or 2 SIDs; this song has %d", in->channels / 3);
    return 0;
  }
  if (in->patterns > SWIZ_MAXPATTERNS)
  {
    snprintf(info->error, sizeof info->error, "%d patterns; SID-Wizard's editor takes %d", in->patterns, SWIZ_MAXPATTERNS);
    return 0;
  }
  if (in->instruments > SWIZ_MAXINSTR)
  {
    snprintf(info->error, sizeof info->error, "%d instruments; SID-Wizard's editor takes %d", in->instruments, SWIZ_MAXINSTR);
    return 0;
  }
  if (outsize < SWIZ_MAXFILE)
  {
    snprintf(info->error, sizeof info->error, "internal: output buffer too small");
    return 0;
  }
  stereo = in->channels == 6;
  songs = in->songs < 1 ? 1 : in->songs;
  if (songs > SWIZ_MAXSUBTUNES) { songs = SWIZ_MAXSUBTUNES; warn |= SWIZ_W_SUBTUNES; }

  memset(wanted, 0, sizeof wanted);
  memset(rowof, 0xff, sizeof rowof);
  findstartinstruments();
  findtablepointers();
  for (i = 1; i <= in->instruments; i++) convertinstrument(i);
  for (i = 0; i < in->patterns; i++) psize[i] = convertpattern(i, pdata[i]);

  // Load address (the editor loads to its own place)
  out[n++] = 0x00;
  out[n++] = stereo ? 0x33 : 0x20;

  // Header, 64 bytes
  {
    unsigned char *h = out + n;
    int pos, a;
    memset(h, 0, 64);
    memcpy(h, stereo ? "SWMS" : "SWM1", 4);
    h[4] = in->multiplier > 1 ? (in->multiplier > 8 ? 8 : in->multiplier) : 1;
    if (stereo)
    {
      for (c = 0; c < 6; c++) h[5 + c] = 0xff;
      h[0x15] = 4;                       // step highlight
    }
    else
    {
      h[5] = 4;                          // step highlight
      h[6] = 1;                          // auto advance
      h[7] = 0x01;                       // tracks bound together
      for (c = 0; c < 3; c++) h[8 + c] = 0xff;
    }
    h[0xb] = 0x40;                       // pattern length for new patterns
    h[0xc] = songs * in->channels;
    h[0xd] = in->patterns;
    h[0xe] = in->instruments;
    // Author and title, upper case, padded with spaces
    pos = 0x18;
    for (a = 0; in->author && in->author[a] && pos < 0x40; a++) h[pos++] = toupper((unsigned char)in->author[a]);
    if (pos < 0x3f && pos > 0x18) h[pos++] = ':';
    for (a = 0; in->name && in->name[a] && pos < 0x40; a++) h[pos++] = toupper((unsigned char)in->name[a]);
    while (pos < 0x40) h[pos++] = ' ';
    n += 64;
  }

  for (s = 0; s < songs; s++)
    for (c = 0; c < in->channels; c++)
      n += writesequence(out + n, in->order[s][c], in->songlen[s][c]);

  for (i = 0; i < in->patterns; i++)
  {
    if (psize[i] > SWIZ_MAXPATTSIZE + 4) warn |= SWIZ_W_PATTSIZE;
    n += writepattern(out + n, pdata[i], psize[i], in->pattlen[i]);
  }

  for (i = 1; i <= in->instruments; i++)
  {
    SWINS *si = &swins[i];
    memcpy(out + n, si->p, SW_PARAMSIZE);
    n += SW_PARAMSIZE;
    memcpy(out + n, si->t, si->tlen);
    n += si->tlen;
    out[n - 1] = SW_PARAMSIZE + si->tlen - 1;            // the last end marker holds the size, for the depacker
    memcpy(out + n, si->name, SW_NAMESIZE);
    n += SW_NAMESIZE;
  }

  // No chords, no tempo programs; the tempo of each subtune: 6, as GoatTracker starts
  for (s = 0; s < songs; s++)
  {
    out[n++] = 0x86;
    out[n++] = 0x84;
  }

  info->size = n;
  info->warnings = warn;
  info->instruments = in->instruments;
  info->patterns = in->patterns;
  info->songs = songs;
  return n;
}

// One instrument as a SID-Wizard instrument file (.swi): the editor's load address, the instrument as in a tune
// (parameters, tables with the size in place of the last end marker) and its name
int sidwizard_instrument(unsigned char *out, int outsize, const SWIZIN *in, int ins, SWIZINFO *info)
{
  SWINS *si = &swins[ins];
  int n = 0;
  memset(info, 0, sizeof *info);
  src = in;
  warn = 0;
  if (ins < 1 || ins >= MAX_INSTR || outsize < 2 + SWIZ_MAXINSTRSIZE + SW_NAMESIZE)
  {
    snprintf(info->error, sizeof info->error, "internal: no such instrument");
    return 0;
  }
  memset(wanted, 0, sizeof wanted);
  memset(rowof, 0xff, sizeof rowof);
  convertinstrument(ins);
  out[n++] = 0xa1;                       // where the editor loads it (its screen buffer)
  out[n++] = 0x04;
  memcpy(out + n, si->p, SW_PARAMSIZE);
  n += SW_PARAMSIZE;
  memcpy(out + n, si->t, si->tlen);
  n += si->tlen;
  out[n - 1] = SW_PARAMSIZE + si->tlen - 1;
  memcpy(out + n, si->name, SW_NAMESIZE);
  n += SW_NAMESIZE;
  info->size = n;
  info->warnings = warn;
  info->instruments = 1;
  return n;
}

void sidwizard_warningtext(char *buf, int size, int warnings)
{
  static const char *text[] = {
    "pattern commands in the wavetable", "waveforms below $10 in the wavetable", "filter control (only the resonance)",
    "a table pointer command with no instrument before it", "instruments bigger than the editor takes",
    "pattern data beyond the editor's 250 bytes", "orderlist entries beyond 126", "subtunes after the 8th",
    "absolute B-7 in the wavetable (a semitone lower)"
  };
  int i, n = 0;
  buf[0] = 0;
  for (i = 0; i < (int)(sizeof text / sizeof text[0]); i++)
  {
    if (!(warnings & (1 << i))) continue;
    int w = snprintf(buf + n, size > n ? size - n : 0, "%s%s", n ? ", " : "", text[i]);
    n += w;
    if (n >= size) break;
  }
}
