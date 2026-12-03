/* The rhymes: each character's verse, its tune, and a small music box that plays the tune.
   The verses are traditional; the tunes are the traditional ones as printed in old nursery-rhyme
   song books (see TUNES). No sound files: every tune is written out below and played from scratch. */
#include "game.h"
#include <math.h>
#include <stdlib.h>

/* in the same order as the characters (npc i, item i). Lines are separated by \n, verses by a blank line. */
const char *RHYMES[NUM_QUESTS] = {
    /* Old King Cole */
    "Old King Cole was a merry old soul,\n"
    "And a merry old soul was he;\n"
    "He called for his pipe, and he called for his bowl,\n"
    "And he called for his fiddlers three.\n"
    "\n"
    "Every fiddler had a fiddle fine,\n"
    "A very fine fiddle had he;\n"
    "Then tweedle-dee went the fiddlers three,\n"
    "And so merry we will be.",
    /* Queen of Hearts */
    "The Queen of Hearts, she made some tarts,\n"
    "All on a summer's day;\n"
    "The Knave of Hearts, he stole those tarts,\n"
    "And took them clean away.\n"
    "\n"
    "The King of Hearts called for the tarts,\n"
    "And beat the Knave full sore;\n"
    "The Knave of Hearts brought back the tarts,\n"
    "And vowed he'd steal no more.",
    /* Humpty Dumpty */
    "Humpty Dumpty sat on a wall,\n"
    "Humpty Dumpty had a great fall;\n"
    "All the King's horses and all the King's men\n"
    "Couldn't put Humpty Dumpty together again.",
    /* Jack and Jill */
    "Jack and Jill went up the hill\n"
    "To fetch a pail of water;\n"
    "Jack fell down and broke his crown,\n"
    "And Jill came tumbling after.",
    /* Old Woman of the Shoe */
    "There was an old woman who lived in a shoe,\n"
    "She had so many children she didn't know what to do;\n"
    "She gave them some broth without any bread,\n"
    "Then kissed them all soundly and put them to bed.",
    /* Peter */
    "Peter, Peter, pumpkin eater,\n"
    "Had a wife and couldn't keep her;\n"
    "He put her in a pumpkin shell,\n"
    "And there he kept her very well.",
    /* Mary */
    "Mary, Mary, quite contrary,\n"
    "How does your garden grow?\n"
    "With silver bells and cockle shells,\n"
    "And pretty maids all in a row.",
    /* Bo Peep */
    "Little Bo Peep has lost her sheep,\n"
    "And doesn't know where to find them;\n"
    "Leave them alone, and they'll come home,\n"
    "Wagging their tails behind them.",
    /* Little Boy Blue */
    "Little Boy Blue, come blow your horn,\n"
    "The sheep's in the meadow, the cow's in the corn.\n"
    "But where is the boy who looks after the sheep?\n"
    "He's under a haycock, fast asleep.\n"
    "\n"
    "Will you wake him? No, not I!\n"
    "For if I do, he'll be sure to cry.",
    /* Mother Hubbard */
    "Old Mother Hubbard\n"
    "Went to the cupboard\n"
    "To give the poor dog a bone;\n"
    "But when she came there\n"
    "The cupboard was bare,\n"
    "And so the poor dog had none.",
    /* Miss Muffet */
    "Little Miss Muffet\n"
    "Sat on a tuffet,\n"
    "Eating her curds and whey;\n"
    "Along came a spider,\n"
    "Who sat down beside her,\n"
    "And frightened Miss Muffet away.",
    /* Jack Horner */
    "Little Jack Horner\n"
    "Sat in the corner,\n"
    "Eating his Christmas pie;\n"
    "He put in his thumb,\n"
    "And pulled out a plum,\n"
    "And said, \"What a good boy am I!\"",
    /* The Crooked Man */
    "There was a crooked man, and he walked a crooked mile,\n"
    "He found a crooked sixpence against a crooked stile;\n"
    "He bought a crooked cat, which caught a crooked mouse,\n"
    "And they all lived together in a little crooked house.",
    /* Jack Be Nimble */
    "Jack be nimble,\n"
    "Jack be quick,\n"
    "Jack jump over\n"
    "The candlestick.",
    /* The Fiddling Cat */
    "Hey diddle diddle,\n"
    "The cat and the fiddle,\n"
    "The cow jumped over the moon;\n"
    "The little dog laughed\n"
    "To see such sport,\n"
    "And the dish ran away with the spoon.",
    /* Tommy Tucker */
    "Little Tommy Tucker\n"
    "Sings for his supper.\n"
    "What shall we give him?\n"
    "White bread and butter.\n"
    "How shall he cut it\n"
    "Without a knife?\n"
    "How will he be married\n"
    "Without a wife?",
    /* Wee Willie Winkie */
    "Wee Willie Winkie runs through the town,\n"
    "Upstairs and downstairs in his nightgown,\n"
    "Rapping at the window, crying through the lock,\n"
    "\"Are the children in their beds? For now it's eight o'clock!\"",
    /* Simple Simon */
    "Simple Simon met a pieman\n"
    "Going to the fair;\n"
    "Said Simple Simon to the pieman,\n"
    "\"Let me taste your ware.\"\n"
    "\n"
    "Simple Simon went a-fishing\n"
    "For to catch a whale;\n"
    "All the water he had got\n"
    "Was in his mother's pail.",
};

/* The tunes, written out note by note in the notes of note.h: T(120) for the tempo, then notes such
   as D4q and rests such as rq, BASS where the second voice starts, and END to finish.

   NULL means the character has no tune yet; the rhyme then shows without music.

   Where they come from (all public domain):
   - with a bass line: Alfred Moffat's settings of the original tunes, on Project Gutenberg with
     their MusicXML: "Our Old Nursery Rhymes" (1911, eBook #61009) and "Little Songs of Long Ago"
     (1912, eBook #55107);
   - melody only, copied by hand from scans on the Internet Archive: J. W. Elliott, "National Nursery
     Rhymes and Nursery Songs" (1870; nationalnurseryr00elli) and L. E. Orth, "Sixty Songs from
     Mother Goose" (1906; sixtysongsfrommo00orth), whose tunes are Orth's own;
   - three rhymes have no old tune to be found, and their tunes were written for this game. */
const Note *TUNES[NUM_QUESTS] = {
    /* Old King Cole: Little Songs of Long Ago, 4/4 */
    (const Note[]){
        T(120), D4q, D4q, Bb4q, Bb4e, A4e, A4e, G4e, Fs4e, G4e, D4q, Fs4e, Fs4e, G4e, G4e, A4q,
        Bb4q, C5q, D5hd, Bb4e, C5e, D5q, Eb5e, D5e, C5q, D5e, C5e, Bb4q, C5e, Bb4e, A4q, Bb4e, C5e,
        D5q, G4e, G4e, Bb4e, A4e, G4e, Fs4e, G4hd, rq, G4e, Fs4e, G4e, A4e, Bb4q, A4e, Bb4e, C5e,
        Bb4e, A4e, G4e, Fs4qd, D4e, G4e, Fs4e, G4e, A4e, Bb4e, Bb4e, C5q, D5hd, Bb4e, C5e, D5q,
        Eb5e, D5e, C5q, D5e, C5e, Bb4q, C5e, Bb4e, A4q, Bb4e, C5e, D5q, G4q, Bb4e, A4e, G4e, Fs4e,
        G4hd, rq, BASS, G3h, G3q, rq, C3h, D3q, rq, Bb3q, A3q, G3q, F3q, Bb2q, F3q, Bb3q, rq, G3q,
        D3q, Fs3q, D3q, G3q, D3q, A3q, rq, Bb2h, rq, D3q, G3q, D3q, G3q, rq, G3q, G3q, G3q, rq,
        Eb3q, Eb3q, Eb3q, rq, G3q, G3q, G3q, F3q, Bb2q, F3q, Bb3q, rq, G3q, D3q, Fs3q, D3q, G3q,
        D3q, A3q, rq, Bb2h, rq, D3q, G3hd, rq, END
    },
    /* Queen of Hearts: Sixty Songs from Mother Goose, melody only, 6/8 */
    (const Note[]){
        T(110), E4e, D5q, E4e, C5q, E4e, Bb4q, D4e, A4q, C4e, G4q, C4e, F4q, D5e, C5h, re, C5e, E5q,
        G4e, Bb4q, D5e, C5q, A4e, F4q, A4e, G4q, F4e, E4q, F4e, G4h, re, C5e, D5q, G4e, Bb4q, D5e,
        C5q, A4e, F4q, E4e, D4q, E4e, F4q, G4e, A4h, re, A4e, E5q, G4e, Bb4q, D5e, C5q, A4e, F4q,
        D4e, C4q, A4e, C4q, G4e, F4h, re, re, END
    },
    /* Humpty Dumpty: Our Old Nursery Rhymes, 6/8 */
    (const Note[]){
        T(120), E4q, G4e, F4q, A4e, G4e, A4e, B4e, C5q, re, E4q, G4e, F4q, A4e, G4e, E4e, C4e, D4q,
        re, E4e, E4e, G4e, F4e, F4e, A4e, G4e, A4e, B4e, C5q, C5s, C5s, E5e, D5e, C5e, G4e, C5e,
        C5e, D5e, C5e, B4e, C5qd, BASS, C3q, re, D3q, re, E3q, D3e, C3q, re, C3q, re, D3q, re, E3q,
        Fs3e, G3q, re, C3q, re, D3q, re, E3q, D3e, C3q, re, C4qd, E3qd, F3q, G3e, C3qd, END
    },
    /* Jack and Jill: Our Old Nursery Rhymes, 6/8 */
    (const Note[]){
        T(150), G4q, G4e, G4q, G4e, C5q, C5e, C5q, C5e, D5q, D5e, D5q, D5e, E5qd, C5q, re, G4q, G4e,
        G4q, G4e, A4q, A4e, A4q, A4e, G4q, F4e, E4q, D4e, C4qd, C4q, re, BASS, C4q, C4e, C4q, C4e,
        A3q, A3e, A3q, A3e, G3q, G3e, G3q, G3e, TIED(C3h, C3e), re, C4q, C4e, C4q, C4e, F3q, F3e,
        F3q, F3e, G3qd, G2q, F3e, C3qd, C3q, re, END
    },
    /* Old Woman of the Shoe: a new tune, written for the game (no old one found), 6/8 */
    (const Note[]){
        T(140), G4q, G4e, B4q, B4e, A4q, A4e, Fs4q, D4e, G4q, G4e, B4q, D5e, C5qd, A4qd, B4q, B4e,
        C5q, A4e, G4q, G4e, Fs4q, D4e, E4q, Fs4e, G4q, A4e, G4hd, END
    },
    /* Peter: a new tune, written for the game (no old one found), 2/4 */
    (const Note[]){
        T(112), G4e, E4e, G4e, E4e, A4e, G4e, E4q, F4e, D4e, F4e, D4e, G4e, F4e, E4q, E4e, G4e, C5e,
        C5e, B4e, A4e, G4q, A4e, F4e, G4e, E4e, D4e, D4e, C4q, END
    },
    /* Mary, Mary: Our Old Nursery Rhymes, 4/4 */
    (const Note[]){
        T(128), D5q, D5q, B4q, B4q, C5q, B4e, C5e, A4q, A4q, B4q, B4e, B4e, D5q, B4q, A4hd, D4q,
        E4q, Fs4q, G4q, D4q, E4q, Fs4q, G4q, C5q, B4e, B4e, B4q, A4q, A4e, A4e, G4hd, rq, BASS, B3q,
        B3q, G3q, G3q, A3h, D3q, D3q, G3h, B2q, G2q, D3hd, B2q, C3h, B2q, B2q, C3h, B2q, C3q, D3h,
        D3h, G2hd, rq, END
    },
    /* Bo Peep: Our Old Nursery Rhymes, 6/8 */
    (const Note[]){
        T(138), F4e, F4e, F4e, F4q, F4e, G4q, G4e, G4q, G4e, A4e, Bb4e, C5e, C5e, Bb4e, A4e, A4qd,
        G4q, re, C5e, A4e, A4e, A4q, A4e, Bb4e, G4e, G4e, G4q, G4e, A4e, Bb4e, A4e, G4e, F4e, G4e,
        F4qd, F4q, re, BASS, TIED(F3h, F3e), re, TIED(C3h, C3e), re, F3e, G3e, A3e, A3e, G3e, F3e,
        C4qd, C3q, re, F3e, A3e, C4e, F3e, A3e, C4e, E3e, Bb3e, C4e, E3e, Bb3e, C4e, F3e, A3e, C4e,
        C3e, E3e, Bb3e, F3e, A3e, C4e, F3q, re, END
    },
    /* Little Boy Blue: Our Old Nursery Rhymes, 6/8 */
    (const Note[]){
        T(138), D4e, E4e, Fs4e, Fs4q, A4e, B4e, A4e, Fs4e, A4q, A4e, D4e, E4e, Fs4e, Fs4e, Fs4e,
        A4e, B4e, A4e, Fs4e, A4q, re, D5q, D5e, Cs5ed, Cs5s, B4e, B4e, B4e, B4e, A4q, A4e, D5e, D5e,
        D5e, Cs5q, Cs5e, B4q, B4e, A4qd, D4e, E4e, Fs4e, Fs4q, A4e, B4e, A4e, Fs4e, A4q, A4e, A4q,
        A4e, B4ed, B4s, B4e, Cs5e, B4e, Cs5e, D5qd, BASS, D3e, G3e, A3e, A3q, re, G3e, Fs3e, D3e,
        Fs3q, re, D3e, G3e, A3e, A3q, re, G3e, Fs3e, D3e, Fs3q, re, B3qd, A3qd, G3qd, D3q, re, B3qd,
        A3qd, G3qd, D3qd, D3e, G3e, A3e, A3q, re, G3e, Fs3e, D3e, Fs3q, re, A3qd, A3qd, A3q, A3e,
        D3qd, END
    },
    /* Mother Hubbard: Sixty Songs from Mother Goose, the verse and its last bars, melody only, 4/4 */
    (const Note[]){
        T(120), A4q, A4e, C5e, Bb4qd, D5e, C5q, F5ed, D5s, C5e, Bb4e, A4e, G4e, F4q, F4e, A4e, G4qd,
        D5e, G4hd, re, C5e, A4q, A4e, C5e, Bb4qd, D5e, C5q, F5ed, E5s, D5e, C5e, B4e, A4e, G4q,
        G4ed, A4s, B4e, C5e, D5e, E5e, C5h, rq, re, A4e, E5q, D5e, C5e, Bb4q, C5q, F5h, rh, END
    },
    /* Miss Muffet: Our Old Nursery Rhymes, 6/8 */
    (const Note[]){
        T(144), D4e, Fs4e, A4e, A4e, Fs4e, A4e, B4e, D5e, B4e, A4e, Fs4e, re, D4e, Fs4e, A4e, A4e,
        Fs4e, A4e, B4qd, D5q, re, D4e, Fs4e, A4e, A4e, Fs4e, A4e, B4e, D5e, B4e, A4e, Fs4e, D4e,
        D4e, Fs4e, A4e, A4e, Fs4e, A4e, B4qd, D5q, re, BASS, D2q, re, D3qd, B2qd, D3q, re, D2q, re,
        D3qd, G2qd, D3q, re, D2q, re, D3qd, B2qd, D3q, re, D2q, re, D3qd, G2qd, D3q, re, END
    },
    /* Jack Horner: Our Old Nursery Rhymes, 6/8 */
    (const Note[]){
        T(112), Bb4e, A4e, Bb4e, G4q, G4e, A4e, G4e, A4e, F4q, F4e, Bb4e, A4e, Bb4e, G4q, G4e,
        TIED(C5h, C5e), A4e, Bb4e, A4e, Bb4e, G4q, G4e, A4e, G4e, A4e, F4q, F4e, G4e, Bb4e, A4e,
        G4e, F4e, E4e, TIED(F4h, F4e), re, BASS, E3e, Bb3e, C4e, E3e, Bb3e, C4e, F3e, A3e, C4e, F3e,
        A3e, C4e, E3e, Bb3e, C4e, E3e, Bb3e, C4e, F3e, A3e, C4e, F3e, A3e, C4e, E3e, Bb3e, C4e, E3e,
        Bb3e, C4e, F3e, A3e, C4e, A2e, C3e, F3e, Bb2e, D3e, G3e, C3e, G3e, Bb3e, F3e, A3e, C4e, F3q,
        re, END
    },
    /* The Crooked Man: Little Songs of Long Ago, 4/4 */
    (const Note[]){
        T(120), E4e, A4e, A4e, A4e, A4e, A4q, Gs4e, A4e, B4e, B4e, B4e, B4e, B4qd, B4e, Cs5e, Cs5e,
        Cs5e, Cs5e, E5q, D5e, Cs5e, Cs5e, B4e, B4e, B4e, B4qd, E5e, E5e, Cs5e, Cs5e, Cs5e, Cs5qd,
        Cs5e, D5e, B4e, B4e, B4e, B4q, E5e, D5e, Cs5q, B4e, A4e, B4e, B4e, A4e, Gs4e, A4e, A4e, A4e,
        A4e, A4q, BASS, re, A3hd, rq, E3hd, rq, A3h, Cs4q, B3e, A3e, E4q, E3q, E3q, rq, Cs4h, Fs3qd,
        re, B3h, E3q, Gs3q, A3q, Cs3q, D3q, E3q, A2q, Fs3q, A2q, END
    },
    /* Jack Be Nimble: Sixty Songs from Mother Goose, melody only, 6/8 */
    (const Note[]){
        T(150), D4q, G4e, B4q, G4e, E4q, G4e, B4q, re, G4q, B4e, D5e, B4e, G4e, A4q, E4e, A4qd, D4q,
        G4e, B4q, G4e, E4q, G4e, B4q, re, A4q, C5e, E5s, A4ed, E5e, D5q, B4e, G4q, re, END
    },
    /* The Fiddling Cat: National Nursery Rhymes, melody only, 6/8 */
    (const Note[]){
        T(160), A4e, A4e, A4e, A4e, Bb4e, C5e, G4e, G4e, G4e, G4e, F4e, G4e, A4q, A4e, A4e, Bb4e,
        C5e, TIED(G4h, G4e), A4e, Bb4e, Bb4e, Bb4e, Bb4e, C5e, D5e, C5q, A4e, F4e, G4e, A4e, C4q,
        C4e, C4e, D4e, E4e, F4h, re, re, END
    },
    /* Tommy Tucker: Little Songs of Long Ago, 3/8 */
    (const Note[]){
        T(113), D4e, D4e, D4e, G4e, G4e, re, A4e, A4e, A4e, B4e, B4e, re, D5e, D5e, D5e, D5ed, C5s,
        B4e, A4e, G4e, Fs4e, G4e, G4e, re, D4e, D4e, D4e, G4e, G4e, G4e, A4e, A4e, A4e, B4q, re,
        D5e, D5e, D5e, D5ed, C5s, B4e, A4e, G4e, Fs4e, G4q, re, BASS, G3q, D3e, B2q, re, D3e, Fs3e,
        C4e, G3e, B3e, D4e, B2e, D3e, G3e, B2e, D3e, G3e, D3e, A3e, C4e, G3e, B3e, D4e, G3q, D3e,
        B2q, re, D3e, Fs3e, C4e, G3e, B3e, D4e, B2e, D3e, G3e, B2e, D3e, G3e, D3e, A3e, C4e, G3q,
        re, END
    },
    /* Wee Willie Winkie: a new tune, written for the game (no old one found), 6/8 */
    (const Note[]){
        T(120), C5q, A4e, C5q, A4e, Bb4q, G4e, Bb4q, G4e, A4q, F4e, A4q, C5e, G4qd, C4qd, C5q, A4e,
        C5q, A4e, D5q, Bb4e, G4q, E4e, F4q, A4e, G4q, E4e, F4hd, END
    },
    /* Simple Simon: Little Songs of Long Ago, 2/2 */
    (const Note[]){
        T(130), G4qd, Fs4e, E4q, G4q, A4qd, G4e, Fs4e, D4q, re, E4e, E4qd, Fs4qd, Fs4e, G4hd, G4q,
        G4qd, Fs4e, E4q, G4q, A4qd, G4e, Fs4e, D4q, re, E4e, E4qd, Fs4qd, Fs4e, G4hd, rq, C5qd, B4e,
        C5q, D5q, E5q, D5q, C5q, B4q, C5q, B4q, A4q, G4q, B4qd, A4e, G4q, Fs4q, G4qd, Fs4e, E4q,
        G4q, A4qd, G4e, Fs4e, D4e, re, D4e, E4qd, E4e, Fs4q, Fs4q, G4e, G4qd, rh, BASS, G2h, C3h,
        A2h, D3qd, re, C3h, D3h, G2hd, rq, G2h, C3h, A2h, D3qd, re, C3h, D3h, G2hd, rq, E3hd, B2q,
        C3w, A2q, B2q, C3q, Cs3q, D3w, G2h, C3h, A2h, D3q, rq, C3h, D3h, G2h, rh, END
    },
};

/* one sound of the tune: when it starts and how long it lasts (seconds), and its pitch (Hz; 0 for a rest) */
typedef struct { float at, len, hz, vol; } Tone;

/* Lays a tune out in time. Returns how many tones, or -1 if it is not a tune; out may be NULL just to check. */
static int TuneRead(const Note *tune, Tone *out, int max) {
    float quarter = 60.0f / 100, at = 0, vol = 1;
    int n = 0;
    for (; *tune != END; tune++) {
        if (*tune == BASS) { at = 0; vol = 0.5f; continue; }   /* the bass, from the top */
        if (NoteIsTempo(*tune)) {
            int bpm = NoteTempo(*tune);
            if (bpm < 20 || bpm > 400) return -1;
            quarter = 60.0f / (float)bpm;
            continue;
        }
        int pitch = NotePitch(*tune), ticks = NoteTicks(*tune);
        if (*tune < 0 || *tune > 0xFFFF || !ticks || n >= max) return -1;
        float beats = (float)ticks / NOTE_TICKS;
        float hz = pitch ? 440.0f * powf(2.0f, (pitch - 69) / 12.0f) : 0;   /* MIDI numbering: A4 = 69 */
        if (out) out[n] = (Tone){ at, beats * quarter, hz, vol };
        n++;
        at += beats * quarter;
    }
    return n;
}

bool TuneValid(const Note *tune) { return tune && TuneRead(tune, NULL, 1000) > 0; }

/* The music box: every note is a plucked steel tine. It rings on after the next note starts and
   fades on its own, the low notes more slowly than the high ones, with a short bright "tink" at the
   start. Returns the number of samples, or -1 (and *pcm NULL) if it is not a tune. */
int TuneRender(const Note *tune, short **pcm) {
    *pcm = NULL;
    static Tone notes[1000];
    int n = tune ? TuneRead(tune, notes, 1000) : -1;
    if (n <= 0) return -1;
    float end = 0;
    for (int i = 0; i < n; i++) end = fmaxf(end, notes[i].at + notes[i].len);
    const float RING = 1.6f;                              /* how long a note may go on sounding */
    int frames = (int)((end + RING) * TUNE_RATE);
    float *mix = calloc((size_t)frames, sizeof(float));
    for (int i = 0; i < n; i++) {
        if (notes[i].hz <= 0) continue;
        float f = notes[i].hz, decay = 2.2f * powf(f / 440.0f, 0.4f);   /* higher tines die away sooner */
        int from = (int)(notes[i].at * TUNE_RATE), len = (int)(RING * TUNE_RATE);
        if (from + len > frames) len = frames - from;
        for (int k = 0; k < len; k++) {
            float t = (float)k / TUNE_RATE, ph = 2 * PI * f * t;
            float attack = fminf(1, t / 0.003f);
            float s = sinf(ph) * expf(-t * decay)
                    + 0.22f * sinf(2 * ph) * expf(-t * decay * 2.5f)
                    + 0.07f * sinf(3 * ph) * expf(-t * decay * 4)
                    + 0.12f * sinf(5.4f * ph) * expf(-t * 30);   /* the tine's bright, off-key "tink" */
            float tail = k < len - 400 ? 1 : (len - k) / 400.0f;    /* no click where the ringing is cut off */
            mix[from + k] += s * attack * tail * notes[i].vol;
        }
    }
    float peak = 1e-6f;
    for (int i = 0; i < frames; i++) peak = fmaxf(peak, fabsf(mix[i]));
    *pcm = malloc(sizeof(short) * (size_t)frames);
    for (int i = 0; i < frames; i++) (*pcm)[i] = (short)(mix[i] / peak * 0.7f * 32767);
    free(mix);
    return frames;
}
