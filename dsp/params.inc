/* DRECKSCHLEUDER's parameters: P(enum, id, name, min, max, default, kind)
 * kind: C continuous, S switch (0/1), K a choice (0..max, names in TYPE_NAMES). Values are in the units the engine uses. */
P(PUSH,     "push",     "Push",      0.0f, 1.0f, 0.35f, C)   /* the big one: drive, chaos and spread together */
/* TAPE: the tape machine in front of the drive */
P(TAPE,     "tape",     "Tape",      0.0f, 1.0f, 0.5f,  C)   /* how hard the tape is hit: saturation, head bump, glue */
P(AGE,      "age",      "Age",       0.0f, 1.0f, 0.2f,  C)   /* wow and flutter, the highs lost */
/* DRIVE: the overdrive */
P(DRIVE,    "drive",    "Drive",     0.0f, 1.0f, 0.5f,  C)
P(TONE,     "tone",     "Tone",      0.0f, 1.0f, 0.5f,  C)   /* dark .. bright */
/* THE WEB: five masses on springs, pushed by every hit; they move the drive, the bias, the tape and the bands' places */
P(MASS,     "mass",     "Mass",      0.0f, 1.0f, 0.5f,  C)   /* light: nervous; heavy: slow, deep, dirtier */
P(CHAOS,    "chaos",    "Chaos",     0.0f, 1.0f, 0.3f,  C)   /* who is tied to whom, how hard every hit pushes */
/* OUTPUT */
P(SPREAD,   "spread",   "Spread",    0.0f, 1.0f, 0.6f,  C)   /* the dirt flung across the stereo field (grows with the drive) */
P(MIX,      "mix",      "Mix",       0.0f, 1.0f, 1.0f,  C)
P(LEVEL,    "level",    "Level",   -24.0f, 12.0f, 0.0f, C)   /* dB, after the automatic level match */
/* the footswitches */
P(ON,       "on",       "On",        0.0f, 1.0f, 1.0f,  S)
P(COLLAPSE, "collapse", "Collapse",  0.0f, 1.0f, 0.0f,  S)   /* held: the web goes wild */
/* the drive's type: the four ancestors of every overdrive, and the modern screamer */
P(TYPE,     "type",     "Type",      0.0f, 4.0f, 0.0f,  K)   /* SCREAM, OD, BLUES, GOLD, RODENT */
