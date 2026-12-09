#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <termios.h>
#include <string.h>
#include <sys/types.h>
#include <dirent.h> // beyond the struct also define for DT_DIR
#include <sys/ioctl.h>
#include <unistd.h>
#include <limits.h> // for path_max and other

#define MAXENTRY 400

#define CLEAR() printf("\x1b[H\x1b[2J");
#define CLEARROW() printf("\r\033[2K");
#define GOTOYX(row, col) printf("\033[%d;%dH", (row + 1), (col + 1))

struct fileattr
{
  unsigned char d_type; /* Type of file; not supported 
                         by all file system types*/
  char d_name[256]; /* Null-terminated filename */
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

int nextPath(char *newp, char* dest, size_t destSize)
{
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

int loadDir(struct fileattr list[MAXENTRY], size_t *len, char path[PATH_MAX])
{
  DIR *dirStream = opendir(path);
  if(dirStream == NULL)
  {
    perror("opendir\r");
    goto fail;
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

fail:
  return -1;
}

void printDir(const struct fileattr list[MAXENTRY], const size_t len, size_t idx)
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

void turnOnRow(int idx)
{
  GOTOYX(idx % row, 0);
  CLEARROW();
  if(list[idx].d_type == DT_DIR) printf("\e[7m* %s\e[27m", list[idx].d_name);
  else printf("\e[7m%s\e[27m", list[idx].d_name);
}

void turnOffRow(int idx)
{
  GOTOYX(idx % row, 0);
  CLEARROW();
  if(list[idx].d_type == DT_DIR) printf("\e[27m* %s", list[idx].d_name);
  else printf("\e[27m%s", list[idx].d_name);
}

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

// we pass the dir to load
// anyway i will reset to 0 the List idx
int managerLoadDir(size_t idxDir)
{
  if(nextPath(list[idxDir].d_name, path, sizeof(path))) { return -1; }

  char newPath[PATH_MAX];
  if(realpath(path, newPath) == NULL)
  {
    perror("realpath");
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
      if(managerLoadDir(idxList))
      {
        perror("managerLoadDir\r");
        return -1;
      }
    }
  }

  return 0;
}

int main(int argc, char *argv[])
{
  enableRawMode();
  setvbuf(stdout, NULL, _IONBF, 0);
  if(getRowCol())
  {
    perror("getRowCol\r");
    return -1;
  };

  if(loadDir(list, &len, path))
  {
    perror("loadDir\r");
    return -1;
  }
  printDir(list, len, 0);

  turnOnRow(0);

  int returnRead = 0;
  char och = 0, ch = 0; // old characther, characther in charge

  while(returnRead >= 0 && stay)
  {
    och = ch;
    returnRead = read(STDIN_FILENO, &ch, (size_t)1);

    if(returnRead == -1)
    {
      perror("read\r");
      return -1;
    }

    if(handleInput(&och, &ch))
    {
      perror("handleInput\r");
      return -1;
    }

    GOTOYX(row - 1, 0);
    CLEARROW();
    printf("%s", path);
  }

  return 0;

}
