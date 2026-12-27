#pragma once
// Imports the player's own copy of the game: a folder, a .zip, or a CD image (.cue, .bin, .img, .iso).
int import_run(const char*src,const char*dest,char*err,int n);  // 1, or 0 with a message in err
int import_start(const char*src,const char*dest);               // the same in the background
int import_state(const char**err);                              // 0 idle, 1 working, then once: 2 done or 3 failed
extern volatile int import_percent;
int import_ready(const char*dir);                               // the game can be played from there
int import_has_music(const char*dir);
int import_current(const char*src,const char*dir);              // imported by this version, from src (or from anywhere: 0)
void import_clean(const char*dest);                             // removes what an import that was cut off left behind
extern int import_wrong_copy;                                   // the last import failed because of the player's files
