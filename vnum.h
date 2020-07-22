#ifndef VNUM_H
#define VNUM_H

#define XSTR_(s) STR_(s)
#define STR_(s) #s

#define COMMIT XSTR_(N_COMMIT)

extern const char* vnum;
extern const char* commit;

#endif // VNUM_H
