#define _XOPEN_SOURCE 500
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <ftw.h>
#include <limits.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include <sys/types.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/wait.h> 
#include <sys/stat.h>
#include <errno.h>

#define MLPATH PATH_MAX
#define CLEAR() printf("\x1b[H\x1b[2J");

#define CLEARROW() printf("\r\033[2K");
#define GOTOYX(row, col) printf("\033[%d;%dH", (row + 1), (col + 1))

struct termios orig_termios;
char path[MLPATH] = ".";
int ind = 0, len = 0;
int row, col;
char moch, mch;
struct fileattr* list;

struct fileattr
{
  unsigned char d_type; /* Type of file; not supported */
  char d_name[256]; /* Null-terminated filename */
};

void disableRawMode(void)
{
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
}

void enableRawMode(void) 
{
  tcgetattr(STDIN_FILENO, &orig_termios);
  atexit(disableRawMode);
  struct termios raw = orig_termios; 
  // Disabilita flag di input (Ctrl-S/Q, traduzione CR in NL, ecc.)
  raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON); 
  // Disabilita post-processing dell'output (es. traduzione \n in \r\n)
  raw.c_oflag &= ~(OPOST); 
  // Imposta caratteri a 8 bit
  raw.c_cflag |= (CS8); 
  // Disabilita eco, modalità canonica (lettura riga per riga), segnali (Ctrl-C/Z) e Ctrl-V
  raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);

  tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
}

int unlink_cb(const char *fpath, const struct stat *sb, int typeflag, struct FTW *ftwbuf)
{
  int rv = remove(fpath);
  if (rv){ perror(fpath); }
  return rv;
}

int rmrf(char *path)
{
  return nftw(path, unlink_cb, 64, FTW_DEPTH | FTW_PHYS);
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
    perror("ioctl");
    return 1;
  }

  return 0;
}

static int compfileattr(const void* a, const void* b)
{
  const struct fileattr* af = (const struct fileattr*)a;
  const struct fileattr* bf = (const struct fileattr*)b;

  return strcasecmp(af->d_name, bf->d_name);
}

int loadDir(struct fileattr** list, int *len, char tempath[])
{

  // declare dirs and dirp and check for errors
  DIR* dirp = opendir(tempath);
  if(dirp == NULL)
  {
    perror("opendir");
    return -1;
  }
  struct dirent* dirs;

  //ind = 0;

  // see how many file/dir are in the tempath
  *len = 0;
  while((dirs = readdir(dirp)) != NULL) (*len)++;
  struct fileattr* tmp = realloc(*list, (*len) * sizeof(struct fileattr));
  if(!tmp)
  {
    perror("malloc");
    return -1;
  }

  *list = tmp;

  rewinddir(dirp); // riscala l'indice interno a 0 cosi da riscorrere la dir

  int i = 0;
  // print them and assing them all to list[]
  while((dirs = readdir(dirp)) != NULL)
  {
    (*list)[i].d_type = dirs->d_type;
    strcpy((*list)[i].d_name, dirs->d_name);
    i++;
  }

  //list piena di tutte le cartelle
  //momento di sortarle con qsort per lessicograficabilita

  qsort((*list), (size_t)(*len), sizeof(struct fileattr), compfileattr);

  closedir(dirp);

  return 0;
}

void printDir(struct fileattr *list, int *len, int ind)
{
  CLEAR();
  for(int i = ind; i < *len && i < row + ind; i++)
  {
    //i must doing this shit cause the new terminal have auto shift
    //when detects new line at the bottom

    if(i == (row + ind) - 1) //without newline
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

void turnOnRow(int ind)
{
  GOTOYX(ind % row, 0);
  CLEARROW();
  if(list[ind].d_type == DT_DIR) printf("\e[7m* %s\e[27m", list[ind].d_name);
  else printf("\e[7m%s\e[27m", list[ind].d_name);
}

void turnOffRow(int ind)
{
  GOTOYX(ind % row, 0);
  CLEARROW();
  if(list[ind].d_type == DT_DIR) printf("\e[27m* %s", list[ind].d_name);
  else printf("\e[27m%s", list[ind].d_name);
}

int nextPath(char* newp, char* dest)
{
  char next_path[MLPATH];
  int n = snprintf(next_path, sizeof(next_path), "%s/%s", path, newp);
  if (n < 0 || (size_t)n >= sizeof(next_path)) { return -1; }
  strcpy(dest, next_path);
  return 0;
}

int openFile(char* path)
{
  char* editor = getenv("EDITOR");
  if(!editor || !*editor) { editor = "nvim"; }

  disableRawMode();

  pid_t pid = fork();

  if(pid == 0) //son
  {
    char* args[] = { editor, path, NULL };
    execvp(editor, args);

    perror("fork");

    //both work but the -1 return to the various func
    //then exit just finish instantly

    _exit(127);
    //return -1;
  }else //father
  {
    waitpid(pid, NULL, 0);
  }

  enableRawMode();

  return 0;
}

int bsOnList(char* target)
{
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

void input(char* buf, size_t maxLen)
{
  GOTOYX(row, 0);

  char ch; int len = 0; buf[0] = '\0';
  while(read(STDIN_FILENO, &ch, 1) >= 0 && ch != 27 && ch != 13) // esc or 13
  {
    if((ch == 8 || ch == 127) && len > 0) //bs backspace
    {
      buf[--len] = '\0';
    }
    else if((size_t)(len + 1) < maxLen)
    {
      buf[len] = ch;
      buf[++len] = '\0';
    }


    CLEARROW();
    printf("%s", buf);
  }
}

int writeFile(char* path)
{
  FILE* tmp;
  if((tmp = fopen(path, "a")) == NULL){ return -1; }
  fclose(tmp);
  return 0;
}

void movDown()
{
  turnOffRow(ind);
  ind++;
  if((ind - 1) % row > 0 && ind % row == 0){ printDir(list, &len, ind); }
  turnOnRow(ind);
}

void movUp()
{
  turnOffRow(ind);
  ind--;
  if((ind + 1) % row == 0 && ind % row > 0) { printDir(list, &len, ind - row + 1); }
  turnOnRow(ind);
}

int manageLoadDir()
{
  //load a new dir ind to 0 so u can explore it
  if(nextPath(list[ind].d_name, path))
  {
    perror("nextpath");
    return -1;
  }

  char new_path[MLPATH];
  if(realpath(path, new_path) == NULL)
  {
    perror("realpath");
    return -1;
  }

  strcpy(path, new_path);

  if(loadDir(&list, &len, path))
  {
    perror("loadDir");
    return -1;
  }
  printDir(list, &len, ind = 0);

  turnOnRow(ind);

  return 0;
}

int manageOpenFile()
{
  //temporary var per creare il path
  char temp[MLPATH];
  if(nextPath(list[ind].d_name, temp)){ return -1; }
  if(openFile(temp)){ return -1; }

  return 0;
}

int deleteLine(int *ind)
{

  char temp0[MLPATH];
  strcpy(temp0, list[*ind].d_name);

  if (!strcmp(temp0, ".") || !strcmp(temp0, "..")){ return 0; }

  //temporary var per creare il path
  char temp[MLPATH];
  if(nextPath(temp0, temp)){ return -1; }

  int n;
  if(n = rmrf(temp))
  {
    //printf("n(%d)", n);
    perror("rmrf");
    return -1;
  }

  if(*ind == len - 1 && *ind > 0) { (*ind)--; }
  //se l'*indice era sul ultimo lo spostiamo sopra per evitare di stampare memoria sporca al prossimo turnonrow

  loadDir(&list, &len, path);
  printDir(list, &len, *ind - (*ind % row));

  if(len < 0){ return -1; }
  if(*ind < 0){ *ind = 0; }

  turnOnRow(*ind);

  return 0;
}

void goTop()
{
  ind = 0;
  printDir(list, &len, ind);
  turnOnRow(ind);
}

void goBottom()
{
  //take the index in the position to print without
  //seeing bad thing
  int start = (len > 0) ? ((len - 1) / row) * row : 0;
  printDir(list, &len, start);
  turnOnRow(ind = len - 1);
}

void search(char buf[MLPATH])
{
  int tempind = bsOnList(buf);
  if(tempind == -1){ tempind = 0; }

  printDir(list, &len, tempind - (tempind % row));
  turnOnRow(ind = tempind);
}

int handleInput(char ch, char och)
{
  if(ch == 'j' && ind < len - 1)
  {
    movDown();
  }
  else if(ch == 'k' && ind > 0) 
  {
    movUp();
  }
  else if(ch == 13) // carriage return in ascii ENTER
  {
    if(list[ind].d_type == DT_DIR)
    {
      if(manageLoadDir()){ return -1; }

    }else if(list[ind].d_type == DT_REG)
    {
      if(manageOpenFile()){ return -1; }
    }

  }else if(och == 'd')
  {
    //delete current line, greather than 2 he cannot delete the .. ,.
    if(ch == 'd') 
    {
      char buf[2];
      input(buf, (size_t)2);
      if(strcmp("y", buf) == 0)
        if(deleteLine(&ind)){ return -1; }
    }

    // rompe la streak altrimenti basterebbe un altro tasto
    moch = 0;
    mch = 0;

  }else if(och == 'g') //first g
  {
    if(ch == 'g') { goTop(); }

    // rompe la streak altrimenti basterebbe un altro tasto
    moch = 0;
    mch = 0;

  }else if(ch == 'G') // big G
  {
    goBottom();

  }else if(ch == '/')
  {
    char buf[MLPATH];
    input(buf, (size_t)MLPATH);
    search(buf);
  }else if(ch == ':') // colin
  {
    char buf[MLPATH];
    input(buf, (size_t)MLPATH);

    if(!strcmp(buf, "w"))
    {
      //writeFile
      char temp[MLPATH];
      input(buf, (size_t)MLPATH);
      nextPath(buf, temp);

      writeFile(temp);

    }else if(!strcmp(buf, "wd"))
    {
      char temp[MLPATH];
      input(buf, (size_t)MLPATH);
      nextPath(buf, temp);

      if(mkdir(temp, 0755) == -1){ perror("mkdir"); return -1; }
    }

    loadDir(&list, &len, path);
    printDir(list, &len, ind - (ind % row));

    turnOnRow(ind);

  }

  return 0;
}

int main(int argc, char* argv[])
{
  enableRawMode();
  setvbuf(stdout, NULL, _IONBF, 0);
  if(getRowCol()){ return -1; };

  if(argc > 1) strcpy(path, argv[1]);

  //list = malloc(len * sizeof(struct fileattr));
  list = NULL;

  if(loadDir(&list, &len, path)){ return -1; };
  printDir(list, &len, ind);

  turnOnRow(ind);


  int n = 0;
  while(n >= 0 && mch != 'q')
  {
    moch = mch;
    n = read(STDIN_FILENO, &mch, 1);

    if(handleInput(mch, moch)){ return -1; };

    //GOTOYX(11, 0);
    //printf("ch ==> %c, och ==> %c", mch, moch);
  }

  //printf("%s\r\n", list[ind]->d_name);

  free(list);
  return 0;
}
