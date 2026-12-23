/* libc functions nolibc lacks, needed by Embench's slre. Not instrumented, like the rest of the libc. */
int isxdigit(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int tolower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
