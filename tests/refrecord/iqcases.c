/* tests/refrecord/iqcases.c -- scaffolding (TASK110 slice 2): the reader is not written yet */
#include <stdio.h>
#include "../../src/client/vid/header/refrecord.h"

int
IQC_Scan(const char *path, FILE *out, FILE *err)
{
	(void)path;
	(void)out;
	(void)err;

	return 0;
}

#ifndef IQCASES_NO_MAIN
int
main(int argc, char **argv)
{
	return argc == 2 ? IQC_Scan(argv[1], stdout, stderr) : 2;
}
#endif
