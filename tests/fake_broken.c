/* Test helper only: a "Surreal.exe" that says it is version 9.9.9 but exits at once, to test the roll-back when a
   new version doesn't start. Build: windres tests/fake_broken.rc -O coff -o broken.o && gcc -s tests/fake_broken.c broken.o */
int main(void) { return 3; }
