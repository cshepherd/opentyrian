/* FGX: src/loudness.c and src/lds_play.c, with the IIgs's Ensoniq for the
 * AdLib and the Sound Blaster.
 *
 * The music.  fgx/sound/mkmus.c has played Tyrian's songs on OpenTyrian's OPL
 * emulator and written down, 60 times a second, what each of the nine voices
 * was: a wave, a volume and a pitch (doc.mus).  Here each voice is a pair of
 * oscillators, one for each side, and the player only follows that: a voice
 * has a track of notes, a note an envelope (volumes and waves) and a pitch
 * (which may move, and go round), each with a count of frames until its next
 * step.
 *
 * The sounds.  fgx/sound/mksnd.c has made them samples as the DOC has them
 * (doc.snd).  All are read into memory at the start.  The DOC's own 64 KB hold
 * the song's waves (pages 1 to 39) and the sounds in use, as many as fit; one
 * that is not there when it is wanted is sent while it plays, a page ahead, to
 * stay if there is room and it is not too long, or else round a ring of four
 * pages.
 *
 * The player is snd_install's assembly, called by FGX's 60 Hz tick
 * (SYS_SOUND_TICK) in the interrupt.  What it works on is all in one bank,
 * snd_m, by the offsets below; the C here only leaves requests there, a flag
 * last, and the tick clears the flag. */
#include "loudness.h"

#include "file.h"
#include "lds_play.h"
#include "logging.h"
#include "nortsong.h"
#include "opentyr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int audioSampleRate = 11025;
unsigned int song_playing = 0;
bool audio_disabled = false, music_disabled = false, samples_disabled = false;

#undef memcpy

extern char *fgxd_p0, *fgxd_p1;
extern int fgxd_w0, fgxd_w1;
extern long __syscall(int n, int a, int x, int y);
extern int __syscall_c(void);
long ticks(void);

/* snd_m.  Voices' and jobs' entries are two bytes apart; the numbers are in
 * the assembly too. */
#define M_ON      0x0000        /* the music plays */
#define M_VDIRTY  0x0002        /* the volumes' table has changed */
#define M_FRAME   0x0004        /* counts */
#define M_ENDED   0x0006        /* a track has come to its end */
#define M_LONGS   0x0008        /* pages 4 up to here are 1 KB waves */
#define M_FADE    0x000A        /* 1: under way; 0x100: over, and silent */
#define M_FPOS    0x000C
#define M_KANY    0x000E        /* a note has started */
#define M_TW      0x0010        /* tracks: frames left, where, calls' notes left, where back */
#define M_TP      0x0022
#define M_CN      0x0034
#define M_RP      0x0046
#define M_EW      0x0058        /* envelopes: frames left, where */
#define M_EP      0x006A
#define M_PW      0x007C        /* pitches */
#define M_PP      0x008E
#define M_CV      0x00A0        /* the volume now, before the table */
#define M_KF      0x00B2        /* started */
#define M_T       0x00C4        /* scratch */
#define M_MS      0x00C8        /* milliseconds, a fraction (word) and a long */
#define M_SANY    0x00CE        /* a sound is to start */
#define M_SF      0x00D0        /* sounds' voices: start it; page, size, pitch, volume */
#define M_SP      0x00DC
#define M_SZ      0x00E8
#define M_SQ      0x00F4
#define M_VOL     0x0100        /* volumes, for the volume that is set */
#define M_SV      0x0200
#define M_JANY    0x020E
#define M_JL      0x0210        /* pages to send: how many; bytes played since the */
#define M_JC      0x0222        /* last, and a frame; from (word, bank), to; the */
#define M_JR      0x0234        /* ring of four it goes round in, 0: none */
#define M_JA      0x0246
#define M_JB      0x0258
#define M_JD      0x026A
#define M_JM      0x027C
#define M_SC      0x0290        /* a sound's control register, for the left */
/* a sound's, by its number from 0, twice: */
#define T_PAGE    0x0300        /* where it is in the DOC, 0: it is not */
#define T_SIZE    0x034C        /* of its slot, for the DOC; 0: too long for one */
#define T_FREQ    0x0398
#define T_FRAMES  0x03E4        /* how long it is heard */
#define T_RATE    0x0430        /* bytes played a frame */
#define T_PAGES   0x047C        /* 0: there was no room for it */
#define T_SRC     0x04C8
#define T_BANK    0x0514
#define T_AGAIN   0x0560        /* M_FRAME from which to look for a slot again */
#define M_CHV     0x05B0        /* a channel's voice, twice, and 2 */
#define M_VCH     0x05C0        /* a voice's channel, twice, */
#define M_VEN     0x05CC        /* and M_FRAME when it is over */
#define M_VOF     0x05D8        /* the DOC's volumes for the game's 0 to 7 */
#define M_SLS     0x05E8        /* a slot's sound, twice, and 2; 0: it is free */
#define M_SLE     0x0618        /* M_FRAME when that was, or will be, over */
#define M_FRAMEH  0x0648        /* M_FRAME's high word */
#define M_LOOPED  0x064A        /* a track has gone round */
#define M_GLU     0x064C        /* the sound control for registers: $20, and the system volume */
#define M_KON     0x0650        /* the keyboard is asked for its codes */
#define M_KN      0x0652        /* how much of an answer is to come */
#define M_KW      0x0654        /* ticks since it was asked */
#define M_KH      0x0656        /* the ring's next to write, and to read */
#define M_KL      0x0658
#define M_KS      0x065A        /* $C027 as it was */
#define M_KRST    0x065C        /* to be given back: 7F, Reset was pressed; 1 */
#define M_KDOG    0x065E        /* ticks since the game took a key from the ring, or looked */
#define M_KR      0x0660        /* the ring, 32 */
#define M_SONG    0x0700        /* doc.mus's part of a song; its BASE */

static char *snd_m;
static bool snd_on;                         /* there is something to play with: the
                                             * game sets volumes before that */
int snd_bank;                               /* the assembly names it */
int snd_vol_k;
int snd_wrong, snd_t, snd_vol;                       /* doc_check's: not in the direct page, which it moves */
#define MB(o) (*(volatile Uint8 *)(snd_m + (o)))
#define MW(o) (*(volatile Uint16 *)(snd_m + (o)))

/* The tick.  D is the Ensoniq's page of I/O, so $3C to $3F are its control,
 * data and address, and B is snd_m's bank.  A = 8 bits wide, X and Y 16. */
static void snd_install(void)
{
	__asm(
	    "BRL @in",

	    "@tick",
	    "PHB", "PHD", "SEP #$20", "MX %10",
	    "@b1", "LDA #0", "PHA", "PLB", "REP #$20", "MX %00",
	    "LDA #$C000", "TCD",
	    "INC |$0004", "BNE *+5", "INC |$0648",
	    /* 16.68817 ms: 59.92 Hz */
	    "CLC", "LDA |$00C8", "ADC #$B02C", "STA |$00C8", "LDA |$00CA", "ADC #16", "STA |$00CA", "BCC *+5", "INC |$00CC",
	    "LDA #0", "SEP #$20", "MX %10",
	    "LDAL $E100CA", "AND #$0F", "ORA #$20", "STA |$064C", "STA $3C",
	    /* sounds about to start stop what was there */
	    "LDA |$00CE", "BEQ @t_m",
	    "LDX #0",
	    "@sh", "LDA |$00D0,X", "BEQ @sh1",
	    "TXA", "CLC", "ADC #$B2", "STA $3E", "LDA #$03", "STA $3D", "LDA #$13", "STA $3D",
	    "@sh1", "INX", "INX", "CPX #12", "BCC @sh",

	    "@t_m", "LDA |$0000", "BNE *+5", "BRL @t_s",
	    "LDX #0",
	    "BRL @ch",

	    /* a pitch's next step */
	    "@pit", "LDY |$008E,X",
	    "@pi1", "LDA |$0000,Y", "BEQ @ph",
	    "STA |$007C,X",
	    "TXA", "STA $3E", "LDA |$0001,Y", "STA $3D", "STA $3D",
	    "TXA", "ORA #$20", "STA $3E", "LDA |$0002,Y", "STA $3D", "STA $3D",
	    "REP #$21", "MX %00", "TYA", "ADC #3", "STA |$008E,X", "LDA #0", "SEP #$20", "MX %10",
	    "BRL @p1",
	    "@ph", "REP #$20", "MX %00", "LDA |$0001,Y", "BEQ @pl",
	    "LDA #0", "SEP #$20", "MX %10",         /* it stays */
	    "TXA", "STA $3E", "LDA |$0001,Y", "STA $3D", "STA $3D",
	    "TXA", "ORA #$20", "STA $3E", "LDA |$0002,Y", "STA $3D", "STA $3D",
	    "BRL @p1",
	    "MX %00",
	    "@pl", "LDA |$0003,Y", "TAY", "LDA #0", "SEP #$20", "MX %10",   /* it goes round */
	    "BRA @pi1",

	    /* the voices */
	    "@ch", "DEC |$0010,X", "BNE *+5", "BRL @note",
	    "@n1", "DEC |$0058,X", "BEQ @env",
	    "@e1", "DEC |$007C,X", "BEQ @pit",
	    "@p1", "INX", "INX", "CPX #18", "BCC @ch",
	    "BRL @t_v",

	    /* an envelope's next step */
	    "@env", "LDY |$006A,X", "LDA |$0001,Y", "BPL @e2",
	    "AND #$7F", "STA |$0058,X",
	    "TXA", "ORA #$80", "STA $3E", "LDA |$0002,Y", "STA $3D", "STA $3D",
	    "TXA", "ORA #$40", "STA $3E", "LDA |$0000,Y", "STA |$00A0,X", "TAY", "LDA |$0100,Y", "STA $3D", "STA $3D",
	    "LDA |$0058,X", "BEQ @e1",
	    "REP #$21", "MX %00", "LDA |$006A,X", "ADC #3", "STA |$006A,X", "LDA #0", "SEP #$20", "MX %10",
	    "BRA @e1",
	    "@e2", "STA |$0058,X",
	    "TXA", "ORA #$40", "STA $3E", "LDA |$0000,Y", "STA |$00A0,X", "TAY", "LDA |$0100,Y", "STA $3D", "STA $3D",
	    "LDA |$0058,X", "BEQ @e1",
	    "REP #$21", "MX %00", "LDA |$006A,X", "ADC #2", "STA |$006A,X", "LDA #0", "SEP #$20", "MX %10",
	    "BRA @e1",

	    /* a track's next note */
	    "@note", "LDY |$0022,X",
	    "@no1", "LDA |$0000,Y", "BNE *+5", "BRL @ctl",
	    "AND #$7F", "STA |$0010,X",
	    "REP #$20", "MX %00",
	    "LDA |$0001,Y", "CMP #$FFFF", "BEQ @tie", "STA |$006A,X",
	    "LDA |$0003,Y", "CMP #$FFFE", "BEQ @np", "STA |$008E,X", "LDA #1", "STA |$007C,X",
	    "@np", "LDA #1", "STA |$0058,X", "STA |$00B2,X", "STA |$000E",
	    "LDA #0", "SEP #$20", "MX %10",
	    "LDA |$0008", "BEQ @tie",
	    /* one page's or four pages' waves? */
	    "LDY |$006A,X", "LDA |$0001,Y", "BPL @tie",
	    "LDA |$0002,Y", "CMP |$0008", "BCS @n_s", "CMP #4", "BCC @n_s", "LDA #$11", "BRA @n_z",
	    "@n_s", "LDA #$01", "@n_z", "PHA", "TXA", "ORA #$C0", "STA $3E", "PLA", "STA $3D", "STA $3D",
	    "@tie", "REP #$21", "MX %00", "LDA |$0022,X", "ADC #5", "STA |$0022,X",
	    "LDA |$0034,X", "BEQ @nc", "DEC", "STA |$0034,X", "BNE @nc", "LDA |$0046,X", "STA |$0022,X",
	    "@nc", "LDA #0", "SEP #$20", "MX %10",
	    "BRL @n1",
	    "@ctl", "LDA |$0001,Y", "CMP #2", "BEQ @call", "BCS @c_e",
	    "REP #$20", "MX %00", "LDA |$0002,Y", "CMP #$FFFF", "BEQ @c_x", "STA |$0022,X", "TAY", "STA |$064A",
	    "LDA #0", "SEP #$20", "MX %10", "BRL @no1",
	    "MX %00", "@c_x", "INC |$0006", "LDA #0", "SEP #$20", "MX %10",
	    "@c_e", "BRL @n1",
	    "@call", "LDA |$0002,Y", "STA |$0034,X",
	    "REP #$21", "MX %00", "TYA", "ADC #5", "STA |$0046,X", "LDA |$0003,Y", "STA |$0022,X", "TAY",
	    "LDA #0", "SEP #$20", "MX %10", "BRL @no1",

	    /* the volumes again, through another table */
	    "@t_v", "LDA |$000A", "BEQ @v_d",
	    "LDX |$000C", "LDY #32",
	    "REP #$20", "MX %00",
	    "@fd", "LDA |$0100,X", "AND #$00FF", "STA |$00C4", "ASL", "CLC", "ADC |$00C4", "ASL", "ASL", "CLC", "ADC |$00C4",
	    "LSR", "LSR", "LSR", "LSR", "SEP #$20", "MX %10", "STA |$0100,X", "REP #$20", "MX %00",
	    "INX", "DEY", "BNE @fd",
	    "CPX #256", "BCC @fd1",
	    "LDX #0", "INC |$0002", "LDA |$01FF", "AND #$00FF", "BNE @fd1", "LDA #$0100", "STA |$000A",
	    "@fd1", "STX |$000C", "LDA #0", "SEP #$20", "MX %10",
	    "@v_d", "LDA |$0002", "BEQ @t_s",
	    "STZ |$0002",
	    "LDA #$40", "STA $3E", "LDX #0",
	    "@v_1", "LDA |$00A0,X", "TAY", "LDA |$0100,Y", "STA $3D", "STA $3D", "INX", "INX", "CPX #18", "BCC @v_1",

	    /* pages of sounds to the DOC's memory, each when its time comes */
	    "@t_s", "LDA |$020E", "BNE *+5", "BRL @t_k",
	    "LDX #0", "STZ |$020E",
	    "@j", "LDA |$0210,X", "BNE *+5", "BRL @jn",
	    "INC |$020E",
	    "REP #$21", "MX %00", "LDA |$0222,X", "ADC |$0234,X",
	    "@j1", "CMP #256", "BCS *+5", "BRL @js",
	    "SBC #256", "STA |$0222,X",
	    "SEP #$20", "MX %10",
	    "LDA |$064C", "ORA #$40", "STA $3C", "LDA #0", "STA $3E", "LDA |$026A,X", "STA $3F",
	    "PHX", "LDY |$0246,X", "PHB", "LDA |$0258,X", "PHA", "PLB", "LDX #16",
	    "@j3",
	    "LDA |$0000,Y", "STA $3D", "LDA |$0001,Y", "STA $3D", "LDA |$0002,Y", "STA $3D", "LDA |$0003,Y", "STA $3D",
	    "LDA |$0004,Y", "STA $3D", "LDA |$0005,Y", "STA $3D", "LDA |$0006,Y", "STA $3D", "LDA |$0007,Y", "STA $3D",
	    "LDA |$0008,Y", "STA $3D", "LDA |$0009,Y", "STA $3D", "LDA |$000A,Y", "STA $3D", "LDA |$000B,Y", "STA $3D",
	    "LDA |$000C,Y", "STA $3D", "LDA |$000D,Y", "STA $3D", "LDA |$000E,Y", "STA $3D", "LDA |$000F,Y", "STA $3D",
	    "REP #$21", "MX %00", "TYA", "ADC #16", "TAY", "SEP #$20", "MX %10",
	    "DEX", "BNE @j3",
	    "PLB", "PLX",
	    "INC |$0247,X",
	    "LDA |$026A,X", "INC", "LDY |$027C,X", "BEQ @jl", "AND #3", "ORA |$027C,X", "@jl", "STA |$026A,X",
	    "DEC |$0210,X", "BEQ @jd",
	    "REP #$20", "MX %00", "LDA |$0222,X", "BRL @j1",
	    "@js", "STA |$0222,X", "SEP #$20", "MX %10",
	    "@jd", "LDA |$064C", "STA $3C",
	    "@jn", "INX", "INX", "CPX #18", "BCS *+5", "BRL @j",
	    "LDA #0", "XBA", "LDA #0",

	    /* the notes that began, from the start of their waves: stopped only
	     * for a moment, or there is a tick; and the sounds */
	    "@t_k", "LDA |$000E", "BEQ @k_s",
	    "STZ |$000E", "LDX #0",
	    "@k1", "LDA |$00B2,X", "BEQ @k2",
	    "STZ |$00B2,X", "TXA", "ORA #$A0", "STA $3E", "LDA #$03", "STA $3D", "LDA #$13", "STA $3D",
	    "TXA", "ORA #$A0", "STA $3E", "LDA #$00", "STA $3D", "LDA #$10", "STA $3D",
	    "@k2", "INX", "INX", "CPX #18", "BCC @k1",
	    "@k_s", "LDA |$00CE", "BEQ @t_x",
	    "STZ |$00CE", "LDX #0",
	    "@s1", "LDA |$00D0,X", "BEQ @s2",
	    "STZ |$00D0,X",
	    "TXA", "CLC", "ADC #$12", "STA $3E", "LDA |$00F4,X", "STA $3D", "STA $3D",
	    "TXA", "ADC #$32", "STA $3E", "LDA #0", "STA $3D", "STA $3D",
	    "TXA", "ADC #$52", "STA $3E", "LDA |$0200,X", "STA $3D", "STA $3D",
	    "TXA", "ADC #$92", "STA $3E", "LDA |$00DC,X", "STA $3D", "STA $3D",
	    "TXA", "ADC #$D2", "STA $3E", "LDA |$00E8,X", "STA $3D", "STA $3D",
	    "TXA", "ADC #$B2", "STA $3E", "LDA |$0290,X", "STA $3D", "ORA #$10", "STA $3D",
	    "@s2", "INX", "INX", "CPX #12", "BCC @s1",

	    /* the keyboard, a byte a tick: an answer's first, its others, and
	     * then the next question, or the keyboard goes back: after Reset, or
	     * if the game has not looked for 8.5 seconds.  Not in the middle of an
	     * answer, whose bytes hold commands up. */
	    "@t_x", "LDA |$0650", "BNE *+5", "BRL @q_x",
	    "INC |$065E", "BNE @q_0", "INC |$065F", "LDA |$065F", "LSR", "BEQ @q_0", "STA |$065C",
	    "@q_0", "LDA $27", "AND #$20", "BEQ @q_w",
	    "LDA $26", "LDX |$0652", "BNE @q_c",
	    "CMP #$80", "BCC @q_w", "AND #$07", "BEQ @q_a", "INC", "STA |$0652", "BRL @q_x",
	    "@q_c", "DEC |$0652", "CMP #$FF", "BEQ @q_d", "CMP #$7F", "BNE @q_k", "STA |$065C",
	    "@q_k", "LDX |$0656", "STA |$0660,X", "TXA", "INC", "AND #$1F", "STA |$0656",
	    "@q_d", "LDA |$0652", "BEQ @q_a", "BRL @q_x",
	    "@q_a", "LDA |$065C", "BNE @q_r", "LDA $27", "LSR", "BCS @q_x", "LDA #$C2", "STA $26", "STZ |$0654", "BRA @q_x",
	    "@q_w", "INC |$0654", "LDA |$0654", "CMP #30", "BCC @q_x", "STZ |$0652", "BRA @q_a",
	    /* 5, 1, and wait until the 1 is taken */
	    "@q_r", "STZ |$0650", "LDA #5", "LDY #3",
	    "@q_r1", "PHA", "LDX #4000",
	    "@q_r2", "LDA $27", "AND #$20", "BEQ @q_r3", "LDA $26", "@q_r3", "LDA $27", "LSR", "BCC @q_r4", "DEX", "BNE @q_r2",
	    "@q_r4", "PLA", "DEY", "BEQ @q_x", "STA $26", "LDA #1", "BRA @q_r1",
	    "@q_x", "REP #$20", "MX %00", "PLD", "PLB", "RTL",

	    /* snd_m's bank in the code, and where the tick is for the kernel */
	    "@in", "PHB", "LDA snd_bank", "PHK", "PLB", "SEP #$20", "MX %10", "STA |@b1+1", "REP #$20", "MX %00", "PLB",
	    "LDA #@tick", "STA fgxd_w0",
	    "SEP #$20", "MX %10", "PHK", "PLA", "STA fgxd_w1", "STZ fgxd_w1+1", "REP #$20", "MX %00");
	__syscall(137, fgxd_w0, fgxd_w1, 0);                      /* SYS_SOUND_TICK */
}

/* The volume of the whole is the Control Panel's (ReadBParam $1E), as
 * ntpplay(1) has it.  $E100CA is where the ROM keeps it, and changes it when
 * the Control Panel is used; whatever writes to the sound control has it in the
 * low four bits, from there. */
static void system_volume(void)
{
	__asm(
	    "PEA 0", "PEA $001E", "LDX #$0C03", "JSL $E10000", "PLA", "AND #$000F",
	    "SEP #$20", "MX %10", "STAL $E100CA", "REP #$20", "MX %00");
}

/* The Ensoniq as this wants it: 31 oscillators, all stopped and silent, one
 * page to a wave. */
static void doc_init(void)
{
	system_volume();
	__asm(
	    "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDAL $E100CA", "AND #$0F", "ORA #$20", "STAL $E0C03C", "LDA #0", "STAL $E0C03F",
	    "LDA #$A0", "STAL $E0C03E", "LDX #32", "LDA #1", "@d1", "STAL $E0C03D", "DEX", "BNE @d1",
	    "LDA #$40", "STAL $E0C03E", "LDX #32", "LDA #0", "@d2", "STAL $E0C03D", "DEX", "BNE @d2",
	    "LDA #$C0", "STAL $E0C03E", "LDX #32", "LDA #1", "@d3", "STAL $E0C03D", "DEX", "BNE @d3",
	    "LDA #$E1", "STAL $E0C03E", "LDA #$3C", "STAL $E0C03D",
	    "REP #$20", "MX %00", "PLP");
}

/* The tick writes to the Ensoniq as fast as the bus goes, and never asks
 * whether it is busy.  Does that arrive?  A page and 32 registers written that
 * way, read back with every wait there is: how many bytes are wrong. */
static int doc_check(void)
{
	__asm(
	    "PHP", "SEI", "PHD", "LDA #$C000", "TCD", "LDA #0", "STA snd_wrong", "SEP #$20", "MX %10",
	    "LDAL $E100CA", "AND #$0F", "STA snd_vol", "ORA #$60", "STA $3C", "LDA #0", "STA $3E", "LDA #40", "STA $3F", "LDX #64", "LDA #1",
	    "@kc1", "STA $3D", "INC", "STA $3D", "INC", "STA $3D", "INC", "STA $3D", "INC", "DEX", "BNE @kc1",
	    "LDA snd_vol", "ORA #$20", "STA $3C", "LDA #0", "STA $3E", "LDX #16", "LDA #1",
	    "@kc2", "STA $3D", "STA $3D", "INC", "DEX", "BNE @kc2",
	    "LDY #0", "@k3", "LDX #0", "LDA snd_vol", "ORA #$40", "STA $3C", "TYA", "STA $3E", "LDA #40", "STA $3F", "BRL @rd",
	    "@k4", "DEC", "STY snd_t", "CMP snd_t", "BEQ @k5", "INC snd_wrong", "@k5", "INY", "CPY #256", "BCC @k3",
	    "LDY #0", "@k6", "LDX #1", "LDA snd_vol", "STA $3C", "TYA", "STA $3E", "BRL @rd",
	    "@k7", "DEC", "ASL", "STA snd_t", "TYA", "AND #$FE", "CMP snd_t", "BEQ @k8", "INC snd_wrong",
	    "@k8", "INY", "CPY #32", "BCC @k6",
	    "BRL @kx",
	    "@rd", "LDA $3C", "BMI @rd", "LDA $3D", "@rd1", "LDA $3C", "BMI @rd1", "LDA $3D", "CPX #0", "BEQ @k4", "BNE @k7",
	    "@kx", "REP #$20", "MX %00", "PLD", "PLP");
	return snd_wrong;
}

/* n pages from p to the DOC's memory from page `to'; interrupts are off for
 * one at a time.  p's pages do not cross a bank. */
static void doc_pages(const char *p, int to, int n)
{
	fgxd_p0 = (char *)p;
	fgxd_w0 = to;
	fgxd_w1 = n;
	__asm(
	    "LDA fgxd_p0", "STA _fcc_fpr0", "LDA fgxd_p0+2", "STA _fcc_fpr0+2",
	    "@g1", "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDAL $E100CA", "AND #$0F", "ORA #$60", "STAL $E0C03C", "LDA #0", "STAL $E0C03E", "LDA fgxd_w0", "STAL $E0C03F",
	    "LDY #0", "@g2", "LDA [_fcc_fpr0],Y", "STAL $E0C03D", "INY", "CPY #256", "BCC @g2",
	    "REP #$20", "MX %00", "PLP",
	    "INC _fcc_fpr0+1", "INC fgxd_w0", "DEC fgxd_w1", "BNE @g1");
}

/* The music's voices are silent until something sets their volumes. */
static void music_quiet(void)
{
	__asm(
	    "PHP", "SEI", "SEP #$20", "MX %10",
	    "LDAL $E100CA", "AND #$0F", "ORA #$20", "STAL $E0C03C", "LDA #$40", "STAL $E0C03E", "LDX #18", "LDA #0", "@q", "STAL $E0C03D", "DEX", "BNE @q",
	    "REP #$20", "MX %00", "PLP");
}

/* The volumes' table: i times snd_vol_k over 256, 255 at the most. */
static void volume_table(void)
{
	snd_bank = (int)((unsigned long)snd_m >> 16);
	__asm(
	    "PHB", "LDA snd_vol_k", "TAY", "SEP #$20", "MX %10", "LDA snd_bank", "PHA", "PLB", "REP #$20", "MX %00",
	    "STY |$00C6", "STZ |$0100", "TYA", "LDX #1",
	    "@v", "TAY", "XBA", "AND #$00FF", "SEP #$20", "MX %10", "STA |$0100,X", "REP #$21", "MX %00", "TYA",
	    "ADC |$00C6", "BCS @vf", "INX", "CPX #256", "BCC @v", "BCS @ve",
	    "@vf", "INX", "CPX #256", "BCS @ve", "SEP #$20", "MX %10", "LDA #$FF", "@v2", "STA |$0100,X", "INX", "CPX #256", "BCC @v2", "REP #$20", "MX %00",
	    "@ve", "PLB");
}

/* A bank, if that leaves the game the four that it may want later: it does
 * not look whether it got what it asks for. */
#define SPARE 4

static char *snd_malloc(void)
{
	char *p = malloc(0xFFF0UL), *spare[SPARE];
	int i, n = 0;

	for (i = 0; i < SPARE; i++)
		if ((spare[i] = malloc(0xFFF0UL)) != NULL)
			n++;
	for (i = 0; i < SPARE; i++)
		free(spare[i]);
	if (p != NULL && n < SPARE) {
		free(p);
		p = NULL;
	}
	return p;
}

/* ---- doc.mus ---- */

/* The files are read past stdio, which would put 8 KB aside for each in the
 * data bank, and copy. */
static bool doc_read(int fd, void *to, unsigned int n)
{
	return read(fd, to, n) == (int)n;
}

struct song { unsigned long at; unsigned int pages, len, longs, ends; };

static int mus;                             /* its descriptor; open all along */
static struct song *songs;                  /* and the 256 volumes, below */
static Uint16 *vol_k;
static unsigned int n_songs;
static bool song_ends, songs_none = true;
static char *readbuf;                       /* 16 KB */
#define READ 0x4000

static bool load_song(unsigned int n)
{
	const struct song *g = &songs[n];
	unsigned int left, k;
	char *to;

	MB(M_ON) = 0;
	MB(M_KANY) = 0;
	music_quiet();
	lseek(mus, (long)g->at, SEEK_SET);
	k = (g->pages - 1) << 8;
	if (!doc_read(mus, readbuf, k))
		return false;
	doc_pages(readbuf, 1, g->pages - 1);
	to = snd_m + M_SONG;
	for (left = g->len; left > 0; left -= k, to += k) {
		k = left < READ ? left : READ;
		if (!doc_read(mus, readbuf, k))
			return false;
		memcpy(to, readbuf, k);
	}
	MW(M_LONGS) = g->longs ? 4 + 4 * g->longs : 0;
	song_ends = g->ends != 0;
	return true;
}

static void rewind_song(void)
{
	int c, i;

	MB(M_ON) = 0;
	music_quiet();
	for (c = 0; c < 9; c++) {
		i = 2 * c;
		MW(M_TW + i) = MW(M_EW + i) = MW(M_PW + i) = 1;
		MW(M_TP + i) = MW(M_SONG + i);
		MW(M_EP + i) = MW(M_SONG + 18);
		MW(M_PP + i) = MW(M_SONG + 20);
		MW(M_CN + i) = MW(M_CV + i) = MW(M_KF + i) = 0;
	}
	MW(M_ENDED) = MW(M_LOOPED) = 0;
	if (MW(M_FADE)) {
		MW(M_FADE) = 0;
		volume_table();
	}
}

bool fgx_song_playing(void)
{
	return snd_on && !(song_ends && MW(M_ENDED) != 0);
}

bool fgx_song_looped(void)
{
	return snd_on && MW(M_LOOPED) != 0;
}

void play_song(unsigned int song_num)
{
	if (!snd_on || song_num >= n_songs)
		return;
	if (song_num != song_playing || songs_none) {
		if (!load_song(song_num)) {
			logError("Failed to load song %u.", song_num);
			return;
		}
		songs_none = false;
		rewind_song();
		song_playing = song_num;
	}
	if (!music_disabled)
		MB(M_ON) = 1;
	MB(M_VDIRTY) = 1;
}

void restart_song(void)
{
	if (!snd_on || songs_none)
		return;
	rewind_song();
	MB(M_ON) = !music_disabled;
}

void stop_song(void)
{
	if (!snd_on)
		return;
	MB(M_ON) = 0;
	music_quiet();
}

void fade_song(void)
{
	if (!snd_on)
		return;
	MW(M_FPOS) = 0;
	MW(M_FADE) = 1;
}

/* ---- doc.snd ---- */

#define SOUNDS     38                       /* 29 effects, 9 voices */
#define VOICES     6                        /* pairs of oscillators, from 18 */
#define JOBS       9                        /* a voice's ring each, and 3 */
#define RINGS      40                       /* pages: 4 for each voice */
#define SLOTS      64                       /* and 24 slots of 8 pages for whole */
#define N_SLOTS    24                       /* sounds, of up to 4 slots */
#define KEEP       300                      /* one heard so lately stays: 5 s */

struct sound { unsigned long at; unsigned int pages, freq, size, frames, rate, spare; };

static Uint8 music_volume = 223, sample_volume = 223;

static void sample_volumes(void)
{
	unsigned long k = vol_k[sample_volume];
	unsigned int v;
	int i;

	for (i = 0; i < 8; i++) {
		/* mkmus.c's gain: an operator of the AdLib's, 8192 in the mixer, is 100 */
		v = (unsigned int)((k * (i + 1) * 100) >> 9);
		MW(M_VOF + 2 * i) = v > 255 ? 255 : v;
	}
}

void set_volume(Uint8 musicVolume, Uint8 sampleVolume)
{
	if (!snd_on)
		return;
	if (musicVolume != music_volume) {
		music_volume = musicVolume;
		snd_vol_k = vol_k[musicVolume];
		if (MW(M_FADE) == 0) {              /* a song that fades goes on doing so */
			volume_table();
			MB(M_VDIRTY) = MB(M_ON);
		}
	}
	if (sampleVolume != sample_volume) {
		sample_volume = sampleVolume;
		sample_volumes();
	}
}

/* Slots in the DOC's memory for a sound (s: twice its number): free ones, or
 * those nobody has heard for longest, if that is long enough; and it is sent
 * there.  Or else not again for a second. */
static void sound_place(int s)
{
	int n = MW(T_SIZE + s) == 27 ? 2 : MW(T_SIZE + s) == 36 ? 4 : 8;
	int u, i, j, k, best = 0;
	unsigned int now = MW(M_FRAME), age, a, best_age = 0;

	for (j = 2 * VOICES; j < 2 * JOBS && MB(M_JL + j) != 0; j += 2) ;
	for (u = 0; u < 2 * N_SLOTS; u += n) {
		age = 0xFFFF;
		for (i = u; i < u + n; i += 2)
			if (MW(M_SLS + i) != 0) {
				a = now - MW(M_SLE + i);
				if (a >= 0xFE00)                    /* it is still to come */
					a = 0;
				if (a < age)
					age = a;
			}
		if (age > best_age) {
			best_age = age;
			best = u;
			if (age == 0xFFFF)
				break;
		}
	}
	if (best_age < KEEP || j == 2 * JOBS) {
		MW(T_AGAIN + s) = now + 60;
		return;
	}
	for (i = best; i < best + n; i += 2) {
		k = MW(M_SLS + i);
		if (k != 0 && k != s + 2) {
			MW(T_PAGE - 2 + k) = 0;
			for (u = 0; u < 2 * N_SLOTS; u += 2)
				if (MW(M_SLS + u) == k)
					MW(M_SLS + u) = 0;
		}
		MW(M_SLS + i) = s + 2;
	}
	k = SLOTS + 4 * best;
	MW(T_PAGE + s) = k;
	MW(M_JC + j) = 512;                     /* two pages at once, so ahead by one */
	MW(M_JR + j) = MW(T_RATE + s);
	MW(M_JA + j) = MW(T_SRC + s);
	MW(M_JB + j) = MW(T_BANK + s);
	MW(M_JD + j) = k;
	MW(M_JM + j) = 0;
	MW(M_JL + j) = MW(T_PAGES + s);
	MW(M_JANY) = 1;
}

/* Sound s/2 on channel chan at the game's volume vol: from its slot, or round
 * the voice's ring.  False: it is worth looking for a slot for it first.
 * _fcc_fpr0: s, chan * 2; 1: vol * 2, the frame it ends.  X: the voice. */
static bool play_sound(int s, int chan, int vol)
{
	fgxd_w0 = s;
	fgxd_w1 = 2 * chan;
	fgxd_p0 = (char *)(long)(2 * vol);
	__asm(
	    "LDA fgxd_w0", "STA _fcc_fpr0", "LDA fgxd_w1", "STA _fcc_fpr0+2", "LDA fgxd_p0", "STA _fcc_fpr1",
	    "PHB", "SEP #$20", "MX %10", "LDA snd_bank", "PHA", "PLB", "REP #$20", "MX %00",
	    "LDY _fcc_fpr0", "LDA |$047C,Y", "BNE *+5", "BRL @y_no",
	    "LDA |$0300,Y", "BNE @y_v",
	    "LDA |$034C,Y", "BEQ @y_v",
	    "LDA |$0004", "SEC", "SBC |$0560,Y", "BMI @y_v",
	    "LDA #0", "BRL @y_x",
	    /* the channel's voice, one that is free, or the one that ends first */
	    "@y_v", "LDY _fcc_fpr0+2", "LDX |$05B0,Y", "BEQ @y_f",
	    "DEX", "DEX", "TYA", "CMP |$05C0,X", "BEQ @y_h",
	    "@y_f", "LDA #$FFFF", "STA _fcc_fpr2", "LDX #10", "STX _fcc_fpr2+2",
	    "@y_f1", "LDA |$05CC,X", "SEC", "SBC |$0004", "BEQ @y_f2", "CMP #$0200", "BCS @y_f2",
	    "CMP _fcc_fpr2", "BCS @y_f3", "STA _fcc_fpr2", "STX _fcc_fpr2+2",
	    "@y_f3", "DEX", "DEX", "BPL @y_f1", "LDX _fcc_fpr2+2",
	    "@y_f2", "TYA", "STA |$05C0,X", "TXA", "INC", "INC", "STA |$05B0,Y",
	    "@y_h", "STZ |$00D0,X", "STZ |$0210,X",
	    "LDY _fcc_fpr0",
	    "CLC", "LDA |$0004", "ADC |$03E4,Y", "STA |$05CC,X", "STA _fcc_fpr1+2",
	    "LDA |$0398,Y", "STA |$00F4,X",
	    "LDA |$0300,Y", "BEQ @y_r",
	    /* in its slots, which are wanted until then */
	    "STA |$00DC,X", "PHA",
	    "LDA |$034C,Y", "STA |$00E8,X", "LDA #2", "STA |$0290,X",
	    "PLA", "PHX", "SEC", "SBC #64", "LSR", "LSR", "TAX",
	    "@y_s", "LDA _fcc_fpr1+2", "STA |$0618,X", "INX", "INX", "CPX #48", "BCS @y_s1",
	    "LDA |$05E8,X", "DEC", "DEC", "CMP _fcc_fpr0", "BEQ @y_s",
	    "@y_s1", "PLX", "BRL @y_g",
	    /* or by a job, round four pages */
	    "@y_r", "LDA #$12", "STA |$00E8,X", "STZ |$0290,X",
	    "LDA #512", "STA |$0222,X",
	    "LDA |$0430,Y", "STA |$0234,X", "LDA |$04C8,Y", "STA |$0246,X", "LDA |$0514,Y", "STA |$0258,X",
	    "TXA", "ASL", "ADC #40", "STA |$026A,X", "STA |$027C,X", "STA |$00DC,X",
	    "LDA |$047C,Y", "STA |$0210,X", "LDA #1", "STA |$020E",
	    "@y_g", "LDY _fcc_fpr1", "LDA |$05D8,Y", "STA |$0200,X",
	    "LDA #1", "STA |$00D0,X", "STA |$00CE",
	    "@y_no", "LDA #1",
	    "@y_x", "PLB", "STA fgxd_w0");
	return fgxd_w0 != 0;
}

/* The game's name for a sound here is its number, in the count's place. */
void multiSamplePlay(const Sint16 *samples, size_t sampleCount, Uint8 chan, Uint8 vol)
{
	int s;

	(void)samples;
	if (!snd_on)
		return;
	if (music_disabled && MB(M_ON))
		stop_song();
	if (samples_disabled || sampleCount == 0)
		return;
	s = 2 * ((int)sampleCount - 1);
	if (!play_sound(s, chan, vol)) {
		sound_place(s);
		play_sound(s, chan, vol);
	}
}

void loadSndFile(bool xmas)
{
	struct sound d;
	File file;
	unsigned int used = 256, now = MW(M_FRAME);
	char *bank = NULL;
	int f, i;

	if (!snd_on)
		return;
	file = dataFileOpen("doc.snd", "rb");
	if (file.error)
		return;
	f = fileno(file.f);
	for (i = 0; i < SOUNDS; i++) {
		lseek(f, 8L + (long)(xmas && i >= SFX_COUNT ? i + VOICE_COUNT : i) * sizeof d, SEEK_SET);
		if (!doc_read(f, &d, sizeof d))
			break;
		if (used + d.pages > 255) {
			bank = snd_malloc();
			if (bank == NULL)
				break;
			used = 0;
		}
		lseek(f, (long)d.at, SEEK_SET);
		if (!doc_read(f, bank + (used << 8), d.pages << 8))
			break;
		MW(T_SRC + 2 * i) = used << 8;
		MW(T_BANK + 2 * i) = (unsigned long)bank >> 16;
		MW(T_SIZE + 2 * i) = d.size;
		MW(T_FREQ + 2 * i) = d.freq;
		MW(T_FRAMES + 2 * i) = d.frames;
		MW(T_RATE + 2 * i) = d.rate;
		MW(T_AGAIN + 2 * i) = now;
		MW(T_PAGES + 2 * i) = d.pages;
		used += d.pages;
		soundSampleCount[i] = i + 1;
	}
	if (i < SOUNDS)
		logWarn("No room for %d of the %d sounds.", SOUNDS - i, SOUNDS);
	fclose(file.f);
}

/* The tick counts frames, and milliseconds, which is a system call less for who
 * asks for the time: fgx_trace.c, fgx_sdl.c. */
bool fgx_tick_on(void) { return snd_on; }

long fgx_frames(void)
{
	unsigned int lo, hi;

	do {
		hi = MW(M_FRAMEH);
		lo = MW(M_FRAME);
	} while (hi != MW(M_FRAMEH));
	return (long)(((unsigned long)hi << 16) | lo);
}

int fgx_tick_lines(void);                   /* of the screen, since the tick; fgx_trace.c */

unsigned long fgx_ms(void)
{
	unsigned int f, p;
	unsigned long ms;

	do {
		f = MW(M_FRAME);
		ms = *(unsigned long *)(snd_m + M_MS + 2);
		p = fgx_tick_lines();
	} while (f != MW(M_FRAME));
	return ms + (p * 65 >> 10);
}

bool init_audio(void)
{
	static char head[8];
	File file;
	long t;
	int n;

	audio_disabled = true;
	file = dataFileOpen("doc.mus", "rb");
	if (file.error)
		return false;
	mus = fileno(file.f);
	if (!doc_read(mus, head, 8) || memcmp(head, "TyM1", 4) != 0)
		return false;
	n_songs = (Uint8)head[4];
	snd_m = snd_malloc();
	if (snd_m == NULL)
		return false;
	memset(snd_m, 0, M_SONG);
	readbuf = fgx_far_alloc(READ);
	vol_k = fgx_far_alloc(512);
	songs = fgx_far_alloc(n_songs * sizeof *songs);
	doc_read(mus, vol_k, 512);
	doc_read(mus, songs, n_songs * sizeof *songs);
	audio_disabled = false;
	music_volume = tyrMusicVolume;
	snd_vol_k = vol_k[music_volume];
	volume_table();
	sample_volume = fxVolume;
	sample_volumes();
	doc_init();
	if ((n = doc_check()) != 0)
		logWarn("The Ensoniq missed %d of 288 bytes: this machine is too fast for it.", n);
	doc_init();
	t = ticks();                            /* go on from what they were */
	MW(M_FRAME) = (unsigned int)t;
	MW(M_FRAMEH) = (unsigned int)(t >> 16);
	*(unsigned long *)(snd_m + M_MS + 2) = SDL_GetTicks();
	snd_install();
	if (__syscall_c() == 0) {               /* an FGX that has no such tick */
		logWarn("This FGX does not have SYS_SOUND_TICK: no sound.");
		audio_disabled = true;
		return false;
	}
	snd_on = true;
	return true;
}

/* The keyboard's own codes, for a level (fgx_sdl.c).  The console has
 * characters: not when a key comes up, nor two that are down.  But the IIgs's
 * keyboard controller can be told not to look at the keyboard itself, and asked
 * for what it says instead: $C2 is answered with $80, nothing, or $81 and two
 * codes, of keys that went down or, with bit 7, up, $FF for none.  An answer
 * takes it 3.5 ms and comes a byte at a time, 2 ms apart, so the tick does it.
 *
 * Command 3 is to forget the keys that are down, or one of them goes on repeating for
 * good, and Control or Option stays; 4, 1 and 5, 1 are not to look, and to look again:
 * the 1 has to follow at once.  The ROM has an interrupt on for when there is a byte,
 * which FGX has nothing to take, so it is off here.
 *
 * Control-Reset is the controller's own as well, and so does nothing.  The tick
 * sees Reset's code, 7F, and gives the keyboard back, even when the game hangs: the
 * second time it works.  If the game has not looked for keys in 8.5 seconds the tick
 * gives it back too. */
static int kb_status(void)
{
	fgxd_w0 = 0;
	__asm("SEP #$20", "LDAL $E0C027", "STA fgxd_w0", "REP #$20");
	return fgxd_w0;
}

static void kb_int(int s)
{
	fgxd_w0 = s;
	__asm("SEP #$20", "LDA fgxd_w0", "STAL $E0C027", "REP #$20");
}

/* When it has taken the last one.  What it has to say meanwhile is lost: it
 * takes no more until that is read. */
static void kb_tell(int c)
{
	int s, n;

	for (n = 0; n < 8000 && ((s = kb_status()) & 0x21) != 0; n++)
		if (s & 0x20)
			__asm("SEP #$20", "LDAL $E0C026", "REP #$20");
	if (c == 0)
		return;
	fgxd_w0 = c;
	__asm("SEP #$20", "LDA fgxd_w0", "STAL $E0C026", "REP #$20");
}

/* Lines of the screen that a loop of 15,000 clocks takes, the least of three. */
int fgx_line(void);

static int loop_lines(void)
{
	int i, n, least = 262;

	for (i = 0; i < 3; i++)
	{
		n = fgx_line();
		__asm("LDX #3000", "@lp", "DEX", "BNE @lp");
		n = fgx_line() - n;
		if (n < 0)
			n += 262;
		if (n < least)
			least = n;
	}
	return least;
}

void fgx_keys_close(void);

/* False: there is no tick to ask, or an accelerator that goes slow for a while
 * after a command (MAME's ZipGS, 30 ms), and with one every tick would stay so. */
static int loop_before, loop_after;         /* 0: not tried yet */

static bool kb_slows(void) { return loop_after > loop_before + loop_before / 2; }

/* For the end, with TYR_TIMES: not to the console in the middle of a level. */
void fgx_keys_say(void)
{
	if (loop_after != 0)
		printf("tyrian: the keyboard's %s, a loop took %d lines and %d after a command\n",
		    kb_slows() ? "controller makes this accelerator slow, so keys were the console's" : "own codes",
		    loop_before, loop_after);
}

bool fgx_keys_open(void)
{
	const bool try = loop_after == 0;

	if (!snd_on || (!try && kb_slows()))
		return false;
	if (try)
		loop_before = loop_lines();
	MW(M_KS) = kb_status() & 0x54;
	kb_int(MW(M_KS) & 0x44);
	kb_tell(3);
	kb_tell(4);
	kb_tell(1);
	if (try)
		loop_after = loop_lines() + 1;
	kb_tell(0);
	MW(M_KN) = MW(M_KH) = MW(M_KL) = MW(M_KRST) = MW(M_KDOG) = 0;
	MW(M_KW) = 29;                          /* the next tick asks */
	if (kb_slows())
	{
		MW(M_KRST) = 1;
		fgx_keys_close();
		return false;
	}
	MW(M_KON) = 1;
	return true;
}

void fgx_keys_close(void)
{
	long t;

	if (!snd_on || (MB(M_KON) == 0 && MB(M_KRST) == 0))
		return;
	if (MB(M_KON) != 0)                     /* the tick, when an answer is over */
	{
		MB(M_KRST) = 1;
		for (t = ticks(); MB(M_KON) != 0 && ticks() - t < 40; ) ;
	}
	MW(M_KON) = MW(M_KRST) = 0;
	kb_tell(5);
	kb_tell(1);
	kb_tell(3);
	for (t = ticks(); ticks() - t < 3; )    /* the last answer */
		kb_tell(0);
	kb_int(MW(M_KS));
}

int fgx_keys_lost(void) { return MB(M_KRST); }      /* 0x7F: by Reset */

int fgx_keys_next(void)                     /* less than 0: there is none */
{
	unsigned at = MW(M_KL);
	int c;

	MW(M_KDOG) = 0;
	if (at == MW(M_KH))
		return -1;
	c = MB(M_KR + at);
	MW(M_KL) = (at + 1) & 31;
	return c;
}

void deinit_audio(void)
{
	if (!snd_on)
		return;
	fgx_keys_close();
	__syscall(137, 0, 0, 0);
	doc_init();
	snd_on = false;
}

#ifdef TYR_SNDTEST
/* For fgx/harness/sound: every sound, two seconds each, or the songs of
 * TYR_SONGS ("29 3 17") for ten each, and a fade with TYR_FADE; and out. */
void fgx_sound_test(void)
{
	const char *p = getenv("TYR_SONGS");
	int i;

	stop_song();
	for (i = 1; p == NULL && i <= SOUNDS; i++) {
		JE_playSampleNum(i);
		SDL_Delay(2000);
	}
	while (p != NULL && *p != '\0') {
		play_song(atoi(p));
		SDL_Delay(10000);
		if (getenv("TYR_FADE") != NULL) {
			fade_song();
			SDL_Delay(6000);
		}
		while (*p != ' ' && *p != '\0')
			p++;
		while (*p == ' ')
			p++;
	}
	deinit_audio();
	exit(0);
}
#endif
