/* sys_epoc.c - Duke9500: start-up, log and small C library gaps on Symbian's estlib.

   Game data: duke3d*.grp in the first of E:/Duke3D (memory card), C:/Duke3D, D:/Duke3D.
   Extra arguments come from dukeargs.txt in that folder (words separated by spaces).
   The log is dukelog.txt in that folder. */

#include "platform.h"
#include "epocsys.h"

extern int my_main(int argc, char **argv);
extern void setGameDir(char *gameDir);

char *q_where = "start-up";     /* epocsys.cpp's crash report and profiler read this */

static char logfile[64] = "C:/dukelog.txt";

void DukeLog(const char *s)
{
    FILE *f = fopen(logfile, "a");
    if (f)
    {
        fputs(s, f);
        fclose(f);
    }
}

void DukeLogCrashState(void)
{
    DukeLog("Crashed in: ");
    DukeLog(q_where);
    DukeLog("\n");
}

int duke_printf(const char *fmt, ...)
{
    static char buf[1024];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsprintf(buf, fmt, ap);
    va_end(ap);
    DukeLog(buf);
    return n;
}

int duke_puts(const char *s)
{
    DukeLog(s);
    DukeLog("\n");
    return 0;
}

int duke_stricmp(const char *a, const char *b)
{
    int ca, cb;
    do
    {
        ca = tolower((unsigned char)*a++);
        cb = tolower((unsigned char)*b++);
    } while (ca && ca == cb);
    return ca - cb;
}

int duke_strnicmp(const char *a, const char *b, int n)
{
    int ca = 0, cb = 0;
    while (n-- > 0)
    {
        ca = tolower((unsigned char)*a++);
        cb = tolower((unsigned char)*b++);
        if (!ca || ca != cb)
            break;
    }
    return ca - cb;
}

int duke_file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && !S_ISDIR(st.st_mode);
}

int duke_dir_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static char *FindBaseDir(void)
{
    static char *dirs[] = { "E:/Duke3D", "C:/Duke3D", "D:/Duke3D", NULL };
    int i;

    for (i = 0; dirs[i]; i++)
        if (duke_dir_exists(dirs[i]))
            return dirs[i];
    return dirs[0];
}

#define MAX_ARGS 16

int main(int c, char **v)
{
    static char line[256];
    static char *args[MAX_ARGS];
    static char path[64];
    char *base, *p;
    FILE *f;
    int argc = 0;

    base = FindBaseDir();
    sprintf(logfile, "%s/dukelog.txt", base);
    remove(logfile);
    DukeLog("Duke9500 starting\n");
    setGameDir(base);

    args[argc++] = "duke9500";
    sprintf(path, "%s/dukeargs.txt", base);
    f = fopen(path, "r");
    if (f)
    {
        if (fgets(line, sizeof(line), f))
        {
            p = strtok(line, " \t\r\n");
            while (p && argc < MAX_ARGS)
            {
                args[argc++] = p;
                p = strtok(NULL, " \t\r\n");
            }
        }
        fclose(f);
    }

    EpocCatchFloatErrors();
    return my_main(argc, args);
}
