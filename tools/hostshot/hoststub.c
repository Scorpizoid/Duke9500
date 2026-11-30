/* hoststub.c - the phone layer (epocsys.h, epocaudio.h) for a PC build of Duke9500, to get real
   frames out of the real engine. The game, the engine and display_epoc.c are compiled as they are;
   only epocsys.cpp and epocaudio.cpp are replaced by this file.

   No window and no keys: a script says what happens at which frame. The clock is virtual, so a
   shotfile gives the same pictures every time. Lines of shots.txt, in frame order:

     <frame> key <code>                press and release a key (an epocsys code)
     <frame> hold <code>               press and keep it down
     <frame> release <code>
     <frame> pos <x> <y> <z> <ang> <sect> <horiz>   put the player there
     <frame> god                       the player can't die
     <frame> weapon <n>                give every weapon, and select this one
     <frame> pal <n>                   (unused sprites stay as they are)
     <frame> shot <name>               write <name>.raw and <name>.pal
     <frame> quit

   A frame is one EpocVidBlit. The .raw is the 8-bit 320x200 game buffer as it would go to the
   screen, the .pal the palette the phone's blit would use. */

#include "duke3d.h"
#include "epocsys.h"
#include "epocaudio.h"

#undef printf

static unsigned char pal[768];
static unsigned long clock_ms;
static int frame;
static FILE *shotfile;
static char line[512];
static int line_frame = -1;
static int events[32][2];
static int numevents;
static EpocMixFn mixfn;
static void *mixuser;

int EpocVidInit(void) { return 0; }
void EpocVidShutdown(void) {}
int EpocVidWidth(void) { return 640; }
int EpocVidHeight(void) { return 200; }
void EpocVidSetPalette(const unsigned char *aRgb) { memcpy(pal, aRgb, 768); }

static void Shot(const char *name, const unsigned char *src, int w, int h)
{
    char path[512];
    FILE *f;

    sprintf(path, "%s.raw", name);
    f = fopen(path, "wb");
    fwrite(&w, 4, 1, f);
    fwrite(&h, 4, 1, f);
    fwrite(src, 1, w * h, f);
    fclose(f);
    sprintf(path, "%s.pal", name);
    f = fopen(path, "wb");
    fwrite(pal, 1, 768, f);
    fclose(f);
    fprintf(stderr, "shot %s at frame %d\n", name, frame);
}

static void AddEvent(int down, int key)
{
    if (numevents < 32)
    {
        events[numevents][0] = down;
        events[numevents][1] = key;
        numevents++;
    }
}

static void Teleport(int x, int y, int z, int ang, int sect, int horiz)
{
    struct player_struct *p = &ps[myconnectindex];

    p->posx = p->oposx = x;
    p->posy = p->oposy = y;
    p->posz = p->oposz = z;
    p->ang = p->oang = ang;
    p->horiz = p->ohoriz = horiz;
    p->horizoff = p->ohorizoff = 0;
    p->cursectnum = sect;
    p->on_ground = 1;
    p->posxv = p->posyv = p->poszv = 0;
    p->look_ang = 0;
    setsprite(p->i, x, y, z + PHEIGHT);
    sprite[p->i].ang = ang;
    sprite[p->i].xvel = 0;
    /* the game's own prediction, or the view jumps back */
    myx = omyx = x;
    myy = omyy = y;
    myz = omyz = z;
    myang = omyang = ang;
    myhoriz = omyhoriz = horiz;
    myhorizoff = omyhorizoff = 0;
    mycursectnum = sect;
    myxvel = myyvel = myzvel = 0;
}

static void RunScript(const unsigned char *src, int w, int h)
{
    int a[8];
    char what[64], name[256];

    if (!shotfile)
    {
        shotfile = fopen("shots.txt", "r");
        if (!shotfile)
            return;
        line_frame = -1;
    }
    for (;;)
    {
        if (line_frame < 0)
        {
            if (!fgets(line, sizeof(line), shotfile))
            {
                line_frame = 0x7fffffff;
                return;
            }
            if (sscanf(line, "%d", &line_frame) != 1)
            {
                line_frame = -1;
                continue;
            }
        }
        if (line_frame > frame)
            return;

        what[0] = 0;
        sscanf(line, "%*d %63s", what);
        if (!strcmp(what, "key") && sscanf(line, "%*d %*s %d", &a[0]) == 1)
        {
            AddEvent(1, a[0]);
            AddEvent(0, a[0]);
        }
        else if (!strcmp(what, "hold") && sscanf(line, "%*d %*s %d", &a[0]) == 1)
            AddEvent(1, a[0]);
        else if (!strcmp(what, "release") && sscanf(line, "%*d %*s %d", &a[0]) == 1)
            AddEvent(0, a[0]);
        else if (!strcmp(what, "pos") &&
                 sscanf(line, "%*d %*s %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6)
            Teleport(a[0], a[1], a[2], a[3], a[4], a[5]);
        else if (!strcmp(what, "god"))
            ud.god = 1;
        else if (!strcmp(what, "weapon") && sscanf(line, "%*d %*s %d", &a[0]) == 1)
        {
            struct player_struct *p = &ps[myconnectindex];
            int i;
            for (i = 0; i < MAX_WEAPONS; i++)
            {
                p->gotweapon[i] = 1;
                p->ammo_amount[i] = max_ammo_amount[i];
            }
            p->curr_weapon = a[0];
            p->kickback_pic = 0;
            p->weapon_pos = 0;
        }
        else if (!strcmp(what, "shot") && sscanf(line, "%*d %*s %255s", name) == 1)
            Shot(name, src, w, h);
        else if (!strcmp(what, "quit"))
            exit(0);
        line_frame = -1;
    }
}

void EpocVidBlit(const unsigned char *aSrc, int aW, int aH)
{
    static unsigned char mixout[4096];

    frame++;
    RunScript(aSrc, aW, aH);
    clock_ms += 66;
    /* the audio thread's share of a frame, so sounds end and their locks drop */
    if (mixfn)
    {
        int i;
        for (i = 0; i < 3; i++)
        {
            memset(mixout, 0, sizeof(mixout));
            mixfn(mixuser, mixout, 2048);
        }
    }
}

int EpocVidPollKey(int *aDown, int *aKey)
{
    int i;

    if (numevents == 0)
        return 0;
    *aDown = events[0][0];
    *aKey = events[0][1];
    for (i = 1; i < numevents; i++)
    {
        events[i - 1][0] = events[i][0];
        events[i - 1][1] = events[i][1];
    }
    numevents--;
    return 1;
}

/* a little time for every look, so that a wait on the clock without a frame still ends */
unsigned long EpocTimeMs(void) { return clock_ms += 1; }
unsigned long EpocTimeUs(void) { return (clock_ms += 1) * 1000; }
void EpocSleepMs(int aMs) { clock_ms += aMs; }
int Debug_AvailMem(void) { return 64 * 1024 * 1024; }
void EpocCatchFloatErrors(void) {}
void EpocLogFloatErrors(const char *aWhen) {}
void EpocProfileStart(void) {}
void EpocProfileReport(const char *aTitle) {}
void EpocProfileStop(void) {}
void EpocRaisePriority(void) {}
int EpocMkDir(const char *aPath) { return 0; }

int EpocAudioOpen(int aRate, int aChannels, int aFrames, EpocMixFn aMix, void *aUser)
{
    mixfn = aMix;
    mixuser = aUser;
    return 0;
}
void EpocAudioClose(void) { mixfn = NULL; }
void EpocAudioLock(void) {}
void EpocAudioUnlock(void) {}
