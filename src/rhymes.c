/* The rhymes: each character's verse, its tune, and a small music box that plays the tune.
   The verses are traditional; the tunes are the traditional ones as printed in old nursery-rhyme
   song books (see TUNES). No sound files: every tune is written out below and played from scratch. */
#include "game.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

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

/* The tunes, written out note by note.

     T100       tempo: quarter notes per minute (put it first)
     C4q        a note: letter A-G, then # or b if sharp or flat, then the octave (C4 is middle C),
                then how long: w whole, h half, q quarter, e eighth, s sixteenth; a '.' after it adds half
     C5h+e      lengths joined by + are added together (a half tied to an eighth)
     rq         a rest, as long as a quarter
     /          starts a second voice (the bass) from the beginning again, played more softly
     |          a bar line, only there to make the tune easier to read

   NULL means the character has no tune yet; the rhyme then shows without music.

   Where they come from (all public domain):
   - with a bass line: Alfred Moffat's settings of the original tunes, on Project Gutenberg with
     their MusicXML: "Our Old Nursery Rhymes" (1911, eBook #61009) and "Little Songs of Long Ago"
     (1912, eBook #55107);
   - melody only, copied by hand from scans on the Internet Archive: J. W. Elliott, "National Nursery
     Rhymes and Nursery Songs" (1870; nationalnurseryr00elli) and L. E. Orth, "Sixty Songs from
     Mother Goose" (1906; sixtysongsfrommo00orth), whose tunes are Orth's own;
   - three rhymes have no old tune to be found, and their tunes were written for this game. */
const char *TUNES[NUM_QUESTS] = {
    /* Old King Cole: Little Songs of Long Ago, 4/4 */
    "T120 D4q D4q Bb4q Bb4e A4e A4e G4e F#4e G4e D4q F#4e F#4e G4e G4e A4q Bb4q C5q D5h. Bb4e C5e "
    "D5q Eb5e D5e C5q D5e C5e Bb4q C5e Bb4e A4q Bb4e C5e D5q G4e G4e Bb4e A4e G4e F#4e G4h. rq "
    "G4e F#4e G4e A4e Bb4q A4e Bb4e C5e Bb4e A4e G4e F#4q. D4e G4e F#4e G4e A4e Bb4e Bb4e C5q "
    "D5h. Bb4e C5e D5q Eb5e D5e C5q D5e C5e Bb4q C5e Bb4e A4q Bb4e C5e D5q G4q Bb4e A4e G4e F#4e "
    "G4h. rq / G3h G3q rq C3h D3q rq Bb3q A3q G3q F3q Bb2q F3q Bb3q rq G3q D3q F#3q D3q G3q D3q "
    "A3q rq Bb2h rq D3q G3q D3q G3q rq G3q G3q G3q rq Eb3q Eb3q Eb3q rq G3q G3q G3q F3q Bb2q F3q "
    "Bb3q rq G3q D3q F#3q D3q G3q D3q A3q rq Bb2h rq D3q G3h. rq",
    /* Queen of Hearts: Sixty Songs from Mother Goose, melody only, 6/8 */
    "T110 E4e D5q E4e C5q E4e Bb4q D4e A4q C4e G4q C4e F4q D5e C5h re C5e E5q G4e Bb4q D5e C5q "
    "A4e F4q A4e G4q F4e E4q F4e G4h re C5e D5q G4e Bb4q D5e C5q A4e F4q E4e D4q E4e F4q G4e A4h "
    "re A4e E5q G4e Bb4q D5e C5q A4e F4q D4e C4q A4e C4q G4e F4h re re",
    /* Humpty Dumpty: Our Old Nursery Rhymes, 6/8 */
    "T120 E4q G4e F4q A4e G4e A4e B4e C5q re E4q G4e F4q A4e G4e E4e C4e D4q re E4e E4e G4e F4e "
    "F4e A4e G4e A4e B4e C5q C5s C5s E5e D5e C5e G4e C5e C5e D5e C5e B4e C5q. / C3q re D3q re E3q "
    "D3e C3q re C3q re D3q re E3q F#3e G3q re C3q re D3q re E3q D3e C3q re C4q. E3q. F3q G3e C3q.",
    /* Jack and Jill: Our Old Nursery Rhymes, 6/8 */
    "T150 G4q G4e G4q G4e C5q C5e C5q C5e D5q D5e D5q D5e E5q. C5q re G4q G4e G4q G4e A4q A4e A4q "
    "A4e G4q F4e E4q D4e C4q. C4q re / C4q C4e C4q C4e A3q A3e A3q A3e G3q G3e G3q G3e C3h+e re "
    "C4q C4e C4q C4e F3q F3e F3q F3e G3q. G2q F3e C3q. C3q re",
    /* Old Woman of the Shoe: a new tune, written for the game (no old one found), 6/8 */
    "T140 G4q G4e B4q B4e A4q A4e F#4q D4e G4q G4e B4q D5e C5q. A4q. B4q B4e C5q A4e G4q G4e F#4q "
    "D4e E4q F#4e G4q A4e G4h.",
    /* Peter: a new tune, written for the game (no old one found), 2/4 */
    "T112 G4e E4e G4e E4e A4e G4e E4q F4e D4e F4e D4e G4e F4e E4q E4e G4e C5e C5e B4e A4e G4q A4e "
    "F4e G4e E4e D4e D4e C4q",
    /* Mary, Mary: Our Old Nursery Rhymes, 4/4 */
    "T128 D5q D5q B4q B4q C5q B4e C5e A4q A4q B4q B4e B4e D5q B4q A4h. D4q E4q F#4q G4q D4q E4q "
    "F#4q G4q C5q B4e B4e B4q A4q A4e A4e G4h. rq / B3q B3q G3q G3q A3h D3q D3q G3h B2q G2q D3h. "
    "B2q C3h B2q B2q C3h B2q C3q D3h D3h G2h. rq",
    /* Bo Peep: Our Old Nursery Rhymes, 6/8 */
    "T138 F4e F4e F4e F4q F4e G4q G4e G4q G4e A4e Bb4e C5e C5e Bb4e A4e A4q. G4q re C5e A4e A4e "
    "A4q A4e Bb4e G4e G4e G4q G4e A4e Bb4e A4e G4e F4e G4e F4q. F4q re / F3h+e re C3h+e re F3e "
    "G3e A3e A3e G3e F3e C4q. C3q re F3e A3e C4e F3e A3e C4e E3e Bb3e C4e E3e Bb3e C4e F3e A3e "
    "C4e C3e E3e Bb3e F3e A3e C4e F3q re",
    /* Little Boy Blue: Our Old Nursery Rhymes, 6/8 */
    "T138 D4e E4e F#4e F#4q A4e B4e A4e F#4e A4q A4e D4e E4e F#4e F#4e F#4e A4e B4e A4e F#4e A4q "
    "re D5q D5e C#5e. C#5s B4e B4e B4e B4e A4q A4e D5e D5e D5e C#5q C#5e B4q B4e A4q. D4e E4e "
    "F#4e F#4q A4e B4e A4e F#4e A4q A4e A4q A4e B4e. B4s B4e C#5e B4e C#5e D5q. / D3e G3e A3e A3q "
    "re G3e F#3e D3e F#3q re D3e G3e A3e A3q re G3e F#3e D3e F#3q re B3q. A3q. G3q. D3q re B3q. "
    "A3q. G3q. D3q. D3e G3e A3e A3q re G3e F#3e D3e F#3q re A3q. A3q. A3q A3e D3q.",
    /* Mother Hubbard: Sixty Songs from Mother Goose, the verse and its last bars, melody only, 4/4 */
    "T120 A4q A4e C5e Bb4q. D5e C5q F5e. D5s C5e Bb4e A4e G4e F4q F4e A4e G4q. D5e G4h. re C5e "
    "A4q A4e C5e Bb4q. D5e C5q F5e. E5s D5e C5e B4e A4e G4q G4e. A4s B4e C5e D5e E5e C5h rq re "
    "A4e E5q D5e C5e Bb4q C5q F5h rh",
    /* Miss Muffet: Our Old Nursery Rhymes, 6/8 */
    "T144 D4e F#4e A4e A4e F#4e A4e B4e D5e B4e A4e F#4e re D4e F#4e A4e A4e F#4e A4e B4q. D5q re "
    "D4e F#4e A4e A4e F#4e A4e B4e D5e B4e A4e F#4e D4e D4e F#4e A4e A4e F#4e A4e B4q. D5q re / "
    "D2q re D3q. B2q. D3q re D2q re D3q. G2q. D3q re D2q re D3q. B2q. D3q re D2q re D3q. G2q. D3q "
    "re",
    /* Jack Horner: Our Old Nursery Rhymes, 6/8 */
    "T112 Bb4e A4e Bb4e G4q G4e A4e G4e A4e F4q F4e Bb4e A4e Bb4e G4q G4e C5h+e A4e Bb4e A4e Bb4e "
    "G4q G4e A4e G4e A4e F4q F4e G4e Bb4e A4e G4e F4e E4e F4h+e re / E3e Bb3e C4e E3e Bb3e C4e "
    "F3e A3e C4e F3e A3e C4e E3e Bb3e C4e E3e Bb3e C4e F3e A3e C4e F3e A3e C4e E3e Bb3e C4e E3e "
    "Bb3e C4e F3e A3e C4e A2e C3e F3e Bb2e D3e G3e C3e G3e Bb3e F3e A3e C4e F3q re",
    /* The Crooked Man: Little Songs of Long Ago, 4/4 */
    "T120 E4e A4e A4e A4e A4e A4q G#4e A4e B4e B4e B4e B4e B4q. B4e C#5e C#5e C#5e C#5e E5q D5e "
    "C#5e C#5e B4e B4e B4e B4q. E5e E5e C#5e C#5e C#5e C#5q. C#5e D5e B4e B4e B4e B4q E5e D5e "
    "C#5q B4e A4e B4e B4e A4e G#4e A4e A4e A4e A4e A4q / re A3h. rq E3h. rq A3h C#4q B3e A3e E4q "
    "E3q E3q rq C#4h F#3q. re B3h E3q G#3q A3q C#3q D3q E3q A2q F#3q A2q",
    /* Jack Be Nimble: Sixty Songs from Mother Goose, melody only, 6/8 */
    "T150 D4q G4e B4q G4e E4q G4e B4q re G4q B4e D5e B4e G4e A4q E4e A4q. D4q G4e B4q G4e E4q G4e "
    "B4q re A4q C5e E5s A4e. E5e D5q B4e G4q re",
    /* The Fiddling Cat: National Nursery Rhymes, melody only, 6/8 */
    "T160 A4e A4e A4e A4e Bb4e C5e G4e G4e G4e G4e F4e G4e A4q A4e A4e Bb4e C5e G4h+e A4e Bb4e "
    "Bb4e Bb4e Bb4e C5e D5e C5q A4e F4e G4e A4e C4q C4e C4e D4e E4e F4h re re",
    /* Tommy Tucker: Little Songs of Long Ago, 3/8 */
    "T113 D4e D4e D4e G4e G4e re A4e A4e A4e B4e B4e re D5e D5e D5e D5e. C5s B4e A4e G4e F#4e G4e "
    "G4e re D4e D4e D4e G4e G4e G4e A4e A4e A4e B4q re D5e D5e D5e D5e. C5s B4e A4e G4e F#4e G4q "
    "re / G3q D3e B2q re D3e F#3e C4e G3e B3e D4e B2e D3e G3e B2e D3e G3e D3e A3e C4e G3e B3e D4e "
    "G3q D3e B2q re D3e F#3e C4e G3e B3e D4e B2e D3e G3e B2e D3e G3e D3e A3e C4e G3q re",
    /* Wee Willie Winkie: a new tune, written for the game (no old one found), 6/8 */
    "T120 C5q A4e C5q A4e Bb4q G4e Bb4q G4e A4q F4e A4q C5e G4q. C4q. C5q A4e C5q A4e D5q Bb4e "
    "G4q E4e F4q A4e G4q E4e F4h.",
    /* Simple Simon: Little Songs of Long Ago, 2/2 */
    "T130 G4q. F#4e E4q G4q A4q. G4e F#4e D4q re E4e E4q. F#4q. F#4e G4h. G4q G4q. F#4e E4q G4q "
    "A4q. G4e F#4e D4q re E4e E4q. F#4q. F#4e G4h. rq C5q. B4e C5q D5q E5q D5q C5q B4q C5q B4q "
    "A4q G4q B4q. A4e G4q F#4q G4q. F#4e E4q G4q A4q. G4e F#4e D4e re D4e E4q. E4e F#4q F#4q G4e "
    "G4q. rh / G2h C3h A2h D3q. re C3h D3h G2h. rq G2h C3h A2h D3q. re C3h D3h G2h. rq E3h. B2q "
    "C3w A2q B2q C3q C#3q D3w G2h C3h A2h D3q rq C3h D3h G2h rh",
};

/* one note of the tune: when it starts and how long it lasts (seconds), and its pitch (Hz; 0 for a rest) */
typedef struct { float at, len, hz, vol; } Note;

/* Reads a tune into notes. Returns how many, or -1 if it does not read; out may be NULL just to check. */
static int TuneParse(const char *s, Note *out, int max) {
    float quarter = 60.0f / 100, at = 0, vol = 1;
    int n = 0;
    while (*s) {
        while (*s == ' ' || *s == '\n' || *s == '\t' || *s == '|') s++;
        if (!*s) break;
        if (*s == '/') { at = 0; vol = 0.5f; s++; continue; }   /* the bass, from the top */
        if (*s == 'T') {                                   /* tempo */
            char *end;
            long bpm = strtol(s + 1, &end, 10);
            if (end == s + 1 || bpm < 20 || bpm > 400) return -1;
            quarter = 60.0f / (float)bpm;
            s = end;
            continue;
        }
        float hz = 0;
        if (*s == 'r') s++;
        else {
            static const int STEP[7] = { 9, 11, 0, 2, 4, 5, 7 };     /* A B C D E F G, in semitones above C */
            if (*s < 'A' || *s > 'G') return -1;
            int semis = STEP[*s - 'A'];
            s++;
            if (*s == '#') { semis++; s++; }
            else if (*s == 'b') { semis--; s++; }
            if (*s < '0' || *s > '8') return -1;
            semis += (*s - '0' + 1) * 12;                  /* MIDI numbering: C4 = 60 */
            s++;
            hz = 440.0f * powf(2.0f, (semis - 69) / 12.0f);
        }
        float beats = 0;
        do {
            float b;
            if (*s == '+') s++;
            switch (*s) {
                case 'w': b = 4; break;
                case 'h': b = 2; break;
                case 'q': b = 1; break;
                case 'e': b = 0.5f; break;
                case 's': b = 0.25f; break;
                default: return -1;
            }
            s++;
            if (*s == '.') { b *= 1.5f; s++; }
            beats += b;
        } while (*s == '+');
        if (*s && *s != ' ' && *s != '\n' && *s != '\t' && *s != '|') return -1;   /* stray characters */
        if (n >= max) return -1;
        if (out) out[n] = (Note){ at, beats * quarter, hz, vol };
        n++;
        at += beats * quarter;
    }
    return n;
}

bool TuneValid(const char *tune) { return tune && TuneParse(tune, NULL, 1000) > 0; }

/* The music box: every note is a plucked steel tine. It rings on after the next note starts and
   fades on its own, the low notes more slowly than the high ones, with a short bright "tink" at the
   start. Returns the number of samples, or -1 (and *pcm NULL) if the tune does not read. */
int TuneRender(const char *tune, short **pcm) {
    *pcm = NULL;
    static Note notes[1000];
    int n = tune ? TuneParse(tune, notes, 1000) : -1;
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
