/* Notes: what a tune is written in. A tune is a list of Note values ending in END, such as

       { T(120), D4q, Fs4e, Bb4hd, rq, TIED(C5h, C5e), BASS, G3h, G3q, rq, END }

     T(120)          tempo: quarter notes per minute (put it first)
     D4q             a note: letter A-G, then s or b if sharp or flat, then the octave (C4 is middle C),
                     then how long: w whole, h half, q quarter, e eighth, s sixteenth; a d after it
                     makes it dotted (half as long again). Fs4e is an eighth-note F sharp, Bb4hd a
                     dotted-half B flat. Octaves 1 to 6 are here.
     rq              a rest, as long as a quarter
     TIED(C5h, C5e)  lengths added together (a half tied to an eighth)
     BASS            starts a second voice from the beginning again, played more softly
     END             ends the tune

   Every one of these is a plain number, so a tune can sit in a table or be put together as the game
   runs: NOTE(pitch, ticks) makes any note there is no name for. */
#ifndef NOTE_H
#define NOTE_H

#define NOTE_TICKS 8                                /* ticks in a quarter note */

/* a note from its pitch (MIDI numbering: C4 = 60, and 0 for a rest) and its length in ticks */
#define NOTE(pitch, ticks) (((pitch) << 8) | (ticks))
#define T(bpm)             (0x10000 | (bpm))
#define TIED(a, b)         ((a) + NoteTicks(b))

#define NotePitch(n)   (((n) >> 8) & 0xFF)
#define NoteTicks(n)   ((n) & 0xFF)
#define NoteIsTempo(n) (((n) & 0x30000) == 0x10000)
#define NoteTempo(n)   ((n) & 0xFFFF)

/* one pitch in each of its lengths, and one octave of pitches from its C upwards */
#define NOTE_LENGTHS(name, pitch) \
    name##w = NOTE(pitch, 32), name##wd = NOTE(pitch, 48), \
    name##h = NOTE(pitch, 16), name##hd = NOTE(pitch, 24), \
    name##q = NOTE(pitch, 8),  name##qd = NOTE(pitch, 12), \
    name##e = NOTE(pitch, 4),  name##ed = NOTE(pitch, 6), \
    name##s = NOTE(pitch, 2),  name##sd = NOTE(pitch, 3)
#define NOTE_OCTAVE(o, c) \
    NOTE_LENGTHS(C##o, c),      NOTE_LENGTHS(Cs##o, c + 1), NOTE_LENGTHS(Db##o, c + 1), \
    NOTE_LENGTHS(D##o, c + 2),  NOTE_LENGTHS(Ds##o, c + 3), NOTE_LENGTHS(Eb##o, c + 3), \
    NOTE_LENGTHS(E##o, c + 4),  NOTE_LENGTHS(F##o, c + 5),  NOTE_LENGTHS(Fs##o, c + 6), \
    NOTE_LENGTHS(Gb##o, c + 6), NOTE_LENGTHS(G##o, c + 7),  NOTE_LENGTHS(Gs##o, c + 8), \
    NOTE_LENGTHS(Ab##o, c + 8), NOTE_LENGTHS(A##o, c + 9),  NOTE_LENGTHS(As##o, c + 10), \
    NOTE_LENGTHS(Bb##o, c + 10), NOTE_LENGTHS(B##o, c + 11)

typedef enum {
    END = 0,
    BASS = 0x20000,
    NOTE_LENGTHS(r, 0),
    NOTE_OCTAVE(1, 24), NOTE_OCTAVE(2, 36), NOTE_OCTAVE(3, 48),
    NOTE_OCTAVE(4, 60), NOTE_OCTAVE(5, 72), NOTE_OCTAVE(6, 84),
} Note;

#endif
