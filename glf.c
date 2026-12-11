#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <termios.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <dirent.h> // beyond the struct also define for DT_DIR
#include <unistd.h>
#include <limits.h> // for path_max and other

#define MAXENTRY 400
#define MAXFILE 256

#define CLEAR() printf("\x1b[H\x1b[2J")
#define CLEARROW() printf("\r\x1b[2K")
#define GOTOYX(row, col) printf("\x1b[%d;%dH", (row) + 1, (col) + 1)

struct fileattr
{
  unsigned char d_type; /* Type of file; not supported 
                         by all file system types*/
  char d_name[MAXFILE]; /* Null-terminated filename */
};

char path[PATH_MAX] = ".";
struct fileattr list[MAXENTRY];
size_t len = 0, idxList = 0;

struct termios origTermios;
bool stay = true; // set this to false to quit the manager

int row, col;

void disableRawMode(void)
{
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &origTermios);
}

void enableRawMode(void)
{
  tcgetattr(STDIN_FILENO, &origTermios);
  atexit(disableRawMode);

  struct termios raw = origTermios;
  raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
  raw.c_oflag &= ~(OPOST);
  raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);

  tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
}

int getRowCol()
{
  struct winsize w;
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0) 
  {
    row = w.ws_row;
    col = w.ws_col;
  } else
  {
    perror("ioctl\r");
    return 1;
  }

  return 0;
}

int nextPath(const char *newp, char* dest, size_t destSize)
{
  if (!newp || !dest || destSize == 0) { return -1; }

  char nextPath[PATH_MAX];
  int n = snprintf(nextPath, sizeof(nextPath), "%s/%s", path, newp);
  // the merghe of the path was bigger than the max
  if (n < 0 || (size_t)n >= sizeof(nextPath)) { return -1; }

  snprintf(dest, destSize, "%s", nextPath);
  return 0;
}

static int compfileattr(const void* a, const void* b)
{
  const struct fileattr* af = (const struct fileattr*)a;
  const struct fileattr* bf = (const struct fileattr*)b;

  return strcasecmp(af->d_name, bf->d_name);
}

int loadDir(struct fileattr list[MAXENTRY], size_t *len, const char path[PATH_MAX])
{
  DIR *dirStream = opendir(path);
  if(dirStream == NULL)
  {
    perror("opendir\r");
    return -1;
  }

  struct dirent *nextEntry;
  int idx = 0;
  while((nextEntry = readdir(dirStream)) != NULL && idx < MAXENTRY)
  {
    list[idx].d_type = nextEntry->d_type;
    snprintf(list[idx].d_name, sizeof(list[idx].d_name), "%s", nextEntry->d_name);
    idx++;
  }

  *len = idx;

  qsort(list, *len, sizeof(struct fileattr), compfileattr);

  closedir(dirStream);

  return 0;
}

void printDir(const struct fileattr list[MAXENTRY], size_t len, size_t idx)
{
  CLEAR();

  for(size_t i = idx; i < len && i < row + idx; i++)
  {
    if(i == (row + idx) - 1) //without newline
    {
      if(list[i].d_type == DT_DIR) printf("* %s", list[i].d_name);
      else printf("%s", list[i].d_name);
    }else
    {
      if(list[i].d_type == DT_DIR) printf("* %s\r\n", list[i].d_name);
      else printf("%s\r\n", list[i].d_name);
    }
  }
}

// case insensitive, you need to type the exact thing
// fot a correspond

int onList(const char target[MAXFILE])
{
  if(!target){ return -1; }

  int l = 0, r = len - 1, mid;

  while(l <= r)
  {
    mid = l + (r - l) / 2;
    int res = strcasecmp(target, list[mid].d_name);

    if(res > 0){ l = mid + 1; }
    else if(res < 0) { r = mid - 1; }
    else return mid; //res = 0
  }

  return -1;
}

void turnOnRow(int idx)
{
  GOTOYX(idx % row, 0);
  CLEARROW();
  if (list[idx].d_type == DT_DIR) printf("\x1b[7m* %s\x1b[27m", list[idx].d_name);
  else printf("\x1b[7m%s\x1b[27m", list[idx].d_name);
}

void turnOffRow(int idx)
{
  GOTOYX(idx % row, 0);
  CLEARROW();
  if (list[idx].d_type == DT_DIR) printf("\x1b[27m* %s", list[idx].d_name);
  else printf("\x1b[27m%s", list[idx].d_name);
}

// if row == 1 the printdir is not called but turnOnRow do the job
// to display anyway the actual listindex

void moveUp(size_t *idx)
{
  if(*idx > 0)
  {
    turnOffRow(*idx);
    (*idx)--;
    if((*idx + 1) % row == 0 && *idx % row > 0) { printDir(list, len, *idx - row + 1); }
    turnOnRow(*idx);
  }
}

void movDown(size_t *idx)
{
  if(*idx < len - 1)
  {
    turnOffRow(*idx);
    (*idx)++;
    if((*idx - 1) % row > 0 && *idx % row == 0){ printDir(list, len, *idx); }
    turnOnRow(*idx);
  }
}

void input(char* buf, size_t maxLen)
{
  if(!buf || maxLen == 0) return;

  GOTOYX(row - 1, 0);
  CLEARROW();

  int returnRead;

  char ch = 0;
  int len = 0;
  buf[0] = '\0';

  while(((returnRead = read(STDIN_FILENO, &ch, 1)) > 0) && ch != 27 && ch != 13) // esc or 13
  {

    if(returnRead <= 0 && errno != EINTR)
    {
      perror("read\r");
      break;
    }

    if((ch == 8 || ch == 127) && len > 0) //bs backspace
    {
      buf[--len] = '\0';
    }
    else if((size_t)len + 1 < maxLen && (ch != 8 && ch != 127))
    {
      buf[len] = ch;
      buf[++len] = '\0';
    }

    CLEARROW();
    printf("%s", buf);
  }

}

void search(const char buf[MAXFILE])
{
  // trunk the buffer if is greater
  if(!buf){ return; }

  int tempind = onList(buf);
  if(tempind == -1){ tempind = 0; }

  printDir(list, len, tempind - (tempind % row));
  turnOnRow(idxList = tempind);

}

// we pass the dir to load
// anyway i will reset to 0 the List idx
int managerLoadDir(size_t idxDir)
{
  if(nextPath(list[idxDir].d_name, path, sizeof(path))) { return -1; }

  // should be better in nextPath
  char newPath[PATH_MAX];
  if(realpath(path, newPath) == NULL)
  {
    perror("realpath\r");
    return -1;
  }

  snprintf(path, sizeof(path), "%s", newPath);

  if(loadDir(list, &len, path)) { return -1; }
  // idxList to 0 cause otherwise the
  // idxList could be out of the range [0, len]
  printDir(list, len, idxList = 0);

  turnOnRow(idxList);

  return 0;
}

int writeFile(const char pathToWrite[PATH_MAX])
{
  if(!pathToWrite) { return -1; }

  FILE* tmp;
  if((tmp = fopen(pathToWrite, "a")) == NULL)
  {
    perror("fopen\r");
    return -1;
  }
  fclose(tmp);
  return 0;
}


int managerWriteFile(const char pathToWrite[PATH_MAX])
{
  if(writeFile(pathToWrite))
  {
    perror("writeFile\r");
    return -1;
  }

  if(loadDir(list, &len, path)) { return -1; }
  printDir(list, len, idxList - (idxList % row));
  turnOnRow(idxList);

  return 0;
}

int managerWriteDir(const char pathToWrite[PATH_MAX])
{
  if(mkdir(pathToWrite, 0755) == -1)
  {
    perror("mkdir");
    return -1;
  }

  if(loadDir(list, &len, path)) { return -1; }
  printDir(list, len, idxList - (idxList % row));
  turnOnRow(idxList);

  return 0;
}

// assuming that the file to delete is in the current
// displayed directory

int delete(const char fileToDel[MAXFILE])
{
  char pathToDel[PATH_MAX];

  if(nextPath(fileToDel, pathToDel, PATH_MAX)) { return -1; };

  if(remove(pathToDel))
  {
    perror("remove\r");
    return -1;
  }

  if(loadDir(list, &len, path)) { return -1; }

  if(idxList > len - 1) { idxList = len - 1; }

  printDir(list, len, idxList - (idxList % row));
  turnOnRow(idxList);

  return 0;
}

int handleInput(char *och, char *ch)
{
  if(*ch == 'q') { stay = false; }

  else if(*ch == 'j')
  {
    movDown(&idxList);
  }
  else if(*ch == 'k')
  {
    moveUp(&idxList);
  }else if(*ch == 13) // carriage return or line feed in ascii
  {
    if(list[idxList].d_type == DT_DIR)
    {
      if(managerLoadDir(idxList)) { return -1; }
    }
  }else if(*ch == '/') // search
  {
    char sName[MAXFILE];
    input(sName, sizeof(sName));
    search(sName);
  }else if(*och == 'd')
  {
    if(*ch == 'd')
    {
      char buf[4]; // yes\0
      input(buf, sizeof(buf));
      if(!strcasecmp(buf, "yes"))
      {
        if(delete(list[idxList].d_name)) { return -1; }
      }

      *och = 0; *ch = 0;
    }
  }else if(*ch == ':')
  {
    char buf[3]; // wf\0, wd\0
    input(buf, sizeof(buf));

    if(!strcasecmp(buf, "wf"))
    {
      char file[MAXFILE];
      input(file, MAXFILE);
      char pathFile[PATH_MAX];
      if(nextPath(file, pathFile, PATH_MAX)) { return -1; }
      if(managerWriteFile(pathFile)) { return -1; };

    }else if(!strcasecmp(buf, "wd"))
    {
      char file[MAXFILE];
      input(file, MAXFILE);
      char pathFile[PATH_MAX];
      if(nextPath(file, pathFile, PATH_MAX)) { return -1; }
      if(managerWriteDir(pathFile)) { return -1; };

    }
  }

  return 0;
}

int main(void)
{
  enableRawMode();
  setvbuf(stdout, NULL, _IONBF, 0);
  if(getRowCol()) { return -1; }

  if(loadDir(list, &len, path)) { return -1; }
  printDir(list, len, 0);

  turnOnRow(0);

  int returnRead = 1;
  char och = 0, ch = 0; // old characther, characther in charge

  while(stay)
  {
    och = ch;
    returnRead = read(STDIN_FILENO, &ch, (size_t)1);

    if(returnRead < 0 && errno != EINTR)
    {
      perror("read\r");
      return -1;
    }

    if(handleInput(&och, &ch)) { return -1; }

    ///GOTOYX(row - 1, 0);
    ///CLEARROW();
    ///printf("%s", path);
  }

  return 0;

}
