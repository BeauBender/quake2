/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * =======================================================================
 *
 * The MD5 model parser (md5.h): a tokenizer over a buffer of known
 * length, the md5mesh, md5anim and md5scale grammars over it, and the
 * joint and skinning arithmetic.
 *
 * The tokenizer knows four kinds of token: the punctuation marks { } ( ),
 * a quoted string (on one line), a word (a run of anything else that is
 * not white space) and the end of the text. "//" starts a comment to the
 * end of the line and "/" "*" one to the next "*" "/". A NUL or another
 * control byte anywhere is refused. Numbers are words read by a decimal
 * conversion of its own, not strtod, so the locale, hexadecimal, "nan"
 * and "inf" play no part; a value outside its range is refused, never
 * clamped.
 *
 * An md5scale is JSON, whose ':' and ',' are punctuation marks too (the
 * lexer's json). Its strings have no escapes here: a backslash is an
 * ordinary byte, and no joint's name has a quote.
 *
 * The grammar is the one Doom 3 writes, in its order: MD5Version 10, a
 * commandline string, the counts, then the blocks. Each count is read
 * and held to its cap before the arrays it sizes are allocated, and each
 * numbered entry (vert, tri, weight, frame) must carry its own number.
 * Nothing may follow the last block.
 *
 * A stored quaternion holds x, y and z. This code takes the negative w,
 * -sqrt(1 - x^2 - y^2 - z^2), and composes and applies quaternions with
 * Hamilton's product (a point turns as q v q*). That is equivalent to
 * id Tech 4's form, a positive w with a transposed rotation matrix:
 * (x, y, z, -w) is minus the conjugate of (x, y, z, w), the same turn as
 * the conjugate, whose matrix is the transpose. Where the term under the
 * root is below 0, this code takes w = 0 and scales x, y and z to unit
 * length, so every orientation the parser hands on is a unit quaternion
 * and a chain of joints cannot grow a scale.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "md5.h"

/* The longest word a number may be: a sign, 1 + 10 digits of a
 * position, a point, an exponent, with room to spare. */
#define MD5_MAX_NUMBER 32

typedef enum
{
	MD5_TOK_EOF,
	MD5_TOK_WORD,
	MD5_TOK_STRING,
	MD5_TOK_PUNCT
} md5_tokkind_t;

typedef struct
{
	md5_tokkind_t kind;
	const char *s;     /* not NUL-terminated */
	size_t len;
} md5_tok_t;

typedef struct
{
	const char *p;
	const char *end;
	int line;
	int json;          /* ':' and ',' are punctuation marks */
	md5_error_t *err;
} md5_lex_t;

static md5_status_t
MD5_Fail(md5_error_t *err, int line, md5_status_t status, const char *fmt, ...)
	__attribute__((format(printf, 4, 5)));

static md5_status_t
MD5_Fail(md5_error_t *err, int line, md5_status_t status, const char *fmt, ...)
{
	va_list ap;

	if (err)
	{
		err->status = status;
		err->line = line;
		va_start(ap, fmt);
		vsnprintf(err->reason, sizeof(err->reason), fmt, ap);
		va_end(ap);
	}

	return status;
}

static void
MD5_ClearError(md5_error_t *err)
{
	if (err)
	{
		memset(err, 0, sizeof(*err));
	}
}

/* At most this many bytes of a token go into a reason. */
static int
MD5_ShowLen(const md5_tok_t *tok)
{
	return tok->len > 24 ? 24 : (int)tok->len;
}

static int
MD5_IsSpace(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
		c == '\v' || c == '\f';
}

static int
MD5_IsPunct(const md5_lex_t *lex, char c)
{
	return c == '{' || c == '}' || c == '(' || c == ')' ||
		(lex->json && (c == ':' || c == ','));
}

/* A NUL or a control byte other than white space. */
static int
MD5_IsBad(char c)
{
	unsigned char u = (unsigned char)c;

	return (u < 0x20 && !MD5_IsSpace(c)) || u == 0x7f;
}

static int
MD5_StartsComment(const md5_lex_t *lex, const char *p)
{
	return p + 1 < lex->end && p[0] == '/' && (p[1] == '/' || p[1] == '*');
}

static md5_status_t
MD5_Next(md5_lex_t *lex, md5_tok_t *tok)
{
	const char *p = lex->p;

	tok->kind = MD5_TOK_EOF;
	tok->s = NULL;
	tok->len = 0;

	/* White space and comments. */
	for (;;)
	{
		while (p < lex->end && MD5_IsSpace(*p))
		{
			if (*p == '\n')
			{
				lex->line++;
			}
			p++;
		}

		if (!MD5_StartsComment(lex, p))
		{
			break;
		}

		if (p[1] == '/')
		{
			while (p < lex->end && *p != '\n')
			{
				if (MD5_IsBad(*p))
				{
					return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
							"control byte in a comment");
				}
				p++;
			}
		}
		else
		{
			p += 2;
			for (;;)
			{
				if (p + 1 >= lex->end)
				{
					return MD5_Fail(lex->err, lex->line, MD5_ERR_TRUNCATED,
							"end of file inside a comment");
				}
				if (p[0] == '*' && p[1] == '/')
				{
					p += 2;
					break;
				}
				if (*p == '\n')
				{
					lex->line++;
				}
				else if (MD5_IsBad(*p))
				{
					return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
							"control byte in a comment");
				}
				p++;
			}
		}
	}

	lex->p = p;

	if (p >= lex->end)
	{
		return MD5_OK;
	}

	if (MD5_IsBad(*p))
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"control byte %d", (unsigned char)*p);
	}

	if (MD5_IsPunct(lex, *p))
	{
		tok->kind = MD5_TOK_PUNCT;
		tok->s = p;
		tok->len = 1;
		lex->p = p + 1;
		return MD5_OK;
	}

	if (*p == '"')
	{
		const char *s = ++p;

		for (;;)
		{
			if (p >= lex->end)
			{
				return MD5_Fail(lex->err, lex->line, MD5_ERR_TRUNCATED,
						"end of file inside a string");
			}
			if (*p == '"')
			{
				break;
			}
			if (*p == '\n' || *p == '\r')
			{
				return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
						"newline in a quoted string");
			}
			if (MD5_IsBad(*p))
			{
				return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
						"control byte in a quoted string");
			}
			if ((size_t)(p - s) >= MD5_MAX_TOKEN)
			{
				return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
						"quoted string longer than %d bytes", MD5_MAX_TOKEN);
			}
			p++;
		}

		tok->kind = MD5_TOK_STRING;
		tok->s = s;
		tok->len = (size_t)(p - s);
		lex->p = p + 1;
		return MD5_OK;
	}

	tok->kind = MD5_TOK_WORD;
	tok->s = p;
	while (p < lex->end && !MD5_IsSpace(*p) && !MD5_IsPunct(lex, *p) &&
			*p != '"' && !MD5_IsBad(*p) && !MD5_StartsComment(lex, p))
	{
		if ((size_t)(p - tok->s) >= MD5_MAX_TOKEN)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
					"word longer than %d bytes", MD5_MAX_TOKEN);
		}
		p++;
	}
	tok->len = (size_t)(p - tok->s);
	lex->p = p;
	return MD5_OK;
}

/* The next token, which must not be the end of the text. */
static md5_status_t
MD5_NextNotEof(md5_lex_t *lex, md5_tok_t *tok, const char *expected)
{
	md5_status_t st = MD5_Next(lex, tok);

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok->kind == MD5_TOK_EOF)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_TRUNCATED,
				"end of file, expected %s", expected);
	}
	return MD5_OK;
}

static md5_status_t
MD5_ExpectWord(md5_lex_t *lex, const char *word)
{
	md5_tok_t tok;
	md5_status_t st = MD5_NextNotEof(lex, &tok, word);

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok.kind != MD5_TOK_WORD || tok.len != strlen(word) ||
			memcmp(tok.s, word, tok.len) != 0)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"expected '%s', found '%.*s'", word, MD5_ShowLen(&tok), tok.s);
	}
	return MD5_OK;
}

static md5_status_t
MD5_ExpectPunct(md5_lex_t *lex, char c)
{
	md5_tok_t tok;
	char want[4] = { '\'', c, '\'', '\0' };
	md5_status_t st = MD5_NextNotEof(lex, &tok, want);

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok.kind != MD5_TOK_PUNCT || tok.s[0] != c)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"expected '%c', found '%.*s'", c, MD5_ShowLen(&tok), tok.s);
	}
	return MD5_OK;
}

/* The end of the text, after the last block. */
static md5_status_t
MD5_ExpectEof(md5_lex_t *lex, const char *last)
{
	md5_tok_t tok;
	md5_status_t st = MD5_Next(lex, &tok);

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok.kind != MD5_TOK_EOF)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"'%.*s' after the last %s", MD5_ShowLen(&tok), tok.s, last);
	}
	return MD5_OK;
}

/* A decimal integer that fits an int: an optional '-' and 1 to 10
 * digits. */
static md5_status_t
MD5_ReadInt(md5_lex_t *lex, int *out, const char *what)
{
	md5_tok_t tok;
	md5_status_t st = MD5_NextNotEof(lex, &tok, what);
	long long v = 0;
	size_t i = 0;
	int neg = 0;

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok.kind == MD5_TOK_WORD && tok.len > 0 && tok.s[0] == '-')
	{
		neg = 1;
		i = 1;
	}
	if (tok.kind != MD5_TOK_WORD || i == tok.len)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
				"expected an integer for %s, found '%.*s'", what,
				MD5_ShowLen(&tok), tok.s);
	}
	for (; i < tok.len; i++)
	{
		if (tok.s[i] < '0' || tok.s[i] > '9')
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
					"expected an integer for %s, found '%.*s'", what,
					MD5_ShowLen(&tok), tok.s);
		}
		v = v * 10 + (tok.s[i] - '0');
		if (v > INT32_MAX)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
					"integer for %s out of range: '%.*s'", what,
					MD5_ShowLen(&tok), tok.s);
		}
	}

	*out = neg ? -(int)v : (int)v;
	return MD5_OK;
}

/*
 * A decimal number: an optional sign, digits with an optional point (at
 * least one digit), and an optional exponent of e or E, an optional sign
 * and at least one digit. The first 19 significant digits are kept,
 * which is more than a float holds. A value whose magnitude is above max
 * is refused.
 */
static md5_status_t
MD5_ReadFloat(md5_lex_t *lex, float *out, float max, const char *what)
{
	md5_tok_t tok;
	md5_status_t st = MD5_NextNotEof(lex, &tok, what);
	uint64_t mant = 0;
	int sig = 0, digits = 0, exp10 = 0, neg = 0, eneg = 0, e = 0;
	size_t i = 0;
	double v;

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok.kind != MD5_TOK_WORD)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
				"expected a number for %s, found '%.*s'", what,
				MD5_ShowLen(&tok), tok.s);
	}
	if (tok.len > MD5_MAX_NUMBER)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
				"number for %s longer than %d bytes", what, MD5_MAX_NUMBER);
	}

	if (i < tok.len && (tok.s[i] == '-' || tok.s[i] == '+'))
	{
		neg = tok.s[i] == '-';
		i++;
	}

	/* The integer part, then the fraction. */
	for (; i < tok.len && tok.s[i] >= '0' && tok.s[i] <= '9'; i++)
	{
		digits++;
		if (sig < 19)
		{
			if (mant || tok.s[i] != '0')
			{
				mant = mant * 10 + (uint64_t)(tok.s[i] - '0');
				sig++;
			}
		}
		else
		{
			exp10++;
		}
	}
	if (i < tok.len && tok.s[i] == '.')
	{
		for (i++; i < tok.len && tok.s[i] >= '0' && tok.s[i] <= '9'; i++)
		{
			digits++;
			if (sig < 19)
			{
				if (mant || tok.s[i] != '0')
				{
					mant = mant * 10 + (uint64_t)(tok.s[i] - '0');
					sig++;
				}
				exp10--;
			}
		}
	}

	if (digits > 0 && i < tok.len && (tok.s[i] == 'e' || tok.s[i] == 'E'))
	{
		int edigits = 0;

		i++;
		if (i < tok.len && (tok.s[i] == '-' || tok.s[i] == '+'))
		{
			eneg = tok.s[i] == '-';
			i++;
		}
		for (; i < tok.len && tok.s[i] >= '0' && tok.s[i] <= '9'; i++)
		{
			edigits++;
			if (e < 100000)
			{
				e = e * 10 + (tok.s[i] - '0');
			}
		}
		if (!edigits)
		{
			digits = 0;
		}
	}

	if (!digits || i != tok.len)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
				"not a number for %s: '%.*s'", what, MD5_ShowLen(&tok), tok.s);
	}

	exp10 += eneg ? -e : e;

	if (mant == 0)
	{
		v = 0;
	}
	else if (exp10 > 40)
	{
		/* At least 1e40, beyond any float. */
		v = HUGE_VAL;
	}
	else if (exp10 < -360)
	{
		/* Below 1e-340: zero in a float (and in a double). */
		v = 0;
	}
	else
	{
		double p = 1;
		int k = exp10 < 0 ? -exp10 : exp10;

		while (k-- > 0)
		{
			p *= 10;
		}
		v = exp10 < 0 ? (double)mant / p : (double)mant * p;
	}

	if (!(v <= (double)max))
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
				"number for %s out of range: '%.*s'", what,
				MD5_ShowLen(&tok), tok.s);
	}

	*out = (float)(neg ? -v : v);
	return MD5_OK;
}

/* A quoted name that fits MD5_MAX_NAME with its NUL. */
static md5_status_t
MD5_ReadName(md5_lex_t *lex, char *out, const char *what)
{
	md5_tok_t tok;
	md5_status_t st = MD5_NextNotEof(lex, &tok, what);

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok.kind != MD5_TOK_STRING)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"expected a quoted %s, found '%.*s'", what,
				MD5_ShowLen(&tok), tok.s);
	}
	if (tok.len >= MD5_MAX_NAME)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_COUNT,
				"%s name longer than %d bytes", what, MD5_MAX_NAME - 1);
	}

	memcpy(out, tok.s, tok.len);
	out[tok.len] = '\0';
	return MD5_OK;
}

/* ( n numbers ) */
static md5_status_t
MD5_ReadVec(md5_lex_t *lex, float *out, int n, float max, const char *what)
{
	md5_status_t st;
	int i;

	if ((st = MD5_ExpectPunct(lex, '(')) != MD5_OK)
	{
		return st;
	}
	for (i = 0; i < n; i++)
	{
		if ((st = MD5_ReadFloat(lex, &out[i], max, what)) != MD5_OK)
		{
			return st;
		}
	}
	return MD5_ExpectPunct(lex, ')');
}

/* keyword n, with lo <= n <= hi. */
static md5_status_t
MD5_ReadCount(md5_lex_t *lex, const char *keyword, int lo, int hi, int *out)
{
	md5_status_t st;
	int n;

	if ((st = MD5_ExpectWord(lex, keyword)) != MD5_OK ||
			(st = MD5_ReadInt(lex, &n, keyword)) != MD5_OK)
	{
		return st;
	}
	if (n < lo || n > hi)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_COUNT,
				"%s %d outside %d..%d", keyword, n, lo, hi);
	}

	*out = n;
	return MD5_OK;
}

/* keyword i, where i must be the entry's own number. */
static md5_status_t
MD5_ReadNumbered(md5_lex_t *lex, const char *keyword, int want)
{
	md5_status_t st;
	int n;

	if ((st = MD5_ExpectWord(lex, keyword)) != MD5_OK ||
			(st = MD5_ReadInt(lex, &n, keyword)) != MD5_OK)
	{
		return st;
	}
	if (n != want)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
				"%s %d out of sequence, expected %d", keyword, n, want);
	}
	return MD5_OK;
}

/* MD5Version 10 and the commandline string. */
static md5_status_t
MD5_ReadHeader(md5_lex_t *lex)
{
	md5_tok_t tok;
	md5_status_t st;
	int version;

	if ((st = MD5_ExpectWord(lex, "MD5Version")) != MD5_OK ||
			(st = MD5_ReadInt(lex, &version, "MD5Version")) != MD5_OK)
	{
		return st;
	}
	if (version != 10)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"MD5Version %d, not 10", version);
	}
	if ((st = MD5_ExpectWord(lex, "commandline")) != MD5_OK ||
			(st = MD5_NextNotEof(lex, &tok, "the commandline string")) != MD5_OK)
	{
		return st;
	}
	if (tok.kind != MD5_TOK_STRING)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"expected a quoted string after commandline, found '%.*s'",
				MD5_ShowLen(&tok), tok.s);
	}
	return MD5_OK;
}

/* A parent that is -1 or an earlier joint. */
static md5_status_t
MD5_CheckParent(md5_lex_t *lex, int joint, int parent)
{
	if (parent < -1 || parent >= joint)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
				"joint %d parent %d is not an earlier joint", joint, parent);
	}
	return MD5_OK;
}

/* n elements of size bytes, zeroed; NULL for none or on failure. */
static void *
MD5_Alloc(size_t n, size_t size)
{
	if (n == 0 || size == 0 || n > SIZE_MAX / size)
	{
		return NULL;
	}
	return calloc(n, size);
}

/* The w of a stored quaternion, and the quaternion made unit. */
static void
MD5_CompleteQuat(const float xyz[3], float out[4])
{
	float t = 1.0f - xyz[0] * xyz[0] - xyz[1] * xyz[1] - xyz[2] * xyz[2];

	if (t >= 0)
	{
		out[0] = xyz[0];
		out[1] = xyz[1];
		out[2] = xyz[2];
		out[3] = -sqrtf(t);
	}
	else
	{
		float s = 1.0f / sqrtf(1.0f - t);

		out[0] = xyz[0] * s;
		out[1] = xyz[1] * s;
		out[2] = xyz[2] * s;
		out[3] = 0;
	}
}

/* ( position ) ( orientation ) */
static md5_status_t
MD5_ReadPose(md5_lex_t *lex, md5_pose_t *pose)
{
	md5_status_t st;
	float q[3];

	if ((st = MD5_ReadVec(lex, pose->pos, 3, MD5_MAX_COORD, "a position")) != MD5_OK ||
			(st = MD5_ReadVec(lex, q, 3, MD5_MAX_QUAT, "an orientation")) != MD5_OK)
	{
		return st;
	}
	MD5_CompleteQuat(q, pose->orient);
	return MD5_OK;
}

static md5_status_t
MD5_ReadMesh(md5_lex_t *lex, md5_mesh_t *mesh, int num_joints)
{
	md5_status_t st;
	int i, j;

	if ((st = MD5_ExpectWord(lex, "mesh")) != MD5_OK ||
			(st = MD5_ExpectPunct(lex, '{')) != MD5_OK ||
			(st = MD5_ExpectWord(lex, "shader")) != MD5_OK ||
			(st = MD5_ReadName(lex, mesh->shader, "shader")) != MD5_OK)
	{
		return st;
	}

	/* Vertices. */
	if ((st = MD5_ReadCount(lex, "numverts", 1, MD5_MAX_VERTS,
			&mesh->num_verts)) != MD5_OK)
	{
		return st;
	}
	mesh->verts = MD5_Alloc((size_t)mesh->num_verts, sizeof(*mesh->verts));
	if (!mesh->verts)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NOMEM, "out of memory");
	}
	for (i = 0; i < mesh->num_verts; i++)
	{
		md5_vert_t *v = &mesh->verts[i];

		if ((st = MD5_ReadNumbered(lex, "vert", i)) != MD5_OK ||
				(st = MD5_ReadVec(lex, v->st, 2, MD5_MAX_COORD,
					"a texture coordinate")) != MD5_OK ||
				(st = MD5_ReadInt(lex, &v->start_weight, "a vertex")) != MD5_OK ||
				(st = MD5_ReadInt(lex, &v->num_weights, "a vertex")) != MD5_OK)
		{
			return st;
		}
		if (v->num_weights < 1 || v->num_weights > MD5_MAX_VERT_WEIGHTS)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_COUNT,
					"vertex %d weight count %d outside 1..%d", i,
					v->num_weights, MD5_MAX_VERT_WEIGHTS);
		}
		if (v->start_weight < 0)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
					"vertex %d weights start at %d", i, v->start_weight);
		}
	}

	/* Triangles. */
	if ((st = MD5_ReadCount(lex, "numtris", 1, MD5_MAX_TRIS,
			&mesh->num_tris)) != MD5_OK)
	{
		return st;
	}
	mesh->tris = MD5_Alloc((size_t)mesh->num_tris, sizeof(*mesh->tris));
	if (!mesh->tris)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NOMEM, "out of memory");
	}
	for (i = 0; i < mesh->num_tris; i++)
	{
		if ((st = MD5_ReadNumbered(lex, "tri", i)) != MD5_OK)
		{
			return st;
		}
		for (j = 0; j < 3; j++)
		{
			int v;

			if ((st = MD5_ReadInt(lex, &v, "a triangle")) != MD5_OK)
			{
				return st;
			}
			if (v < 0 || v >= mesh->num_verts)
			{
				return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
						"triangle %d vertex %d outside 0..%d", i, v,
						mesh->num_verts - 1);
			}
			mesh->tris[i][j] = v;
		}
	}

	/* Weights. */
	if ((st = MD5_ReadCount(lex, "numweights", 1, MD5_MAX_WEIGHTS,
			&mesh->num_weights)) != MD5_OK)
	{
		return st;
	}
	mesh->weights = MD5_Alloc((size_t)mesh->num_weights, sizeof(*mesh->weights));
	if (!mesh->weights)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NOMEM, "out of memory");
	}
	for (i = 0; i < mesh->num_weights; i++)
	{
		md5_weight_t *w = &mesh->weights[i];

		if ((st = MD5_ReadNumbered(lex, "weight", i)) != MD5_OK ||
				(st = MD5_ReadInt(lex, &w->joint, "a weight")) != MD5_OK)
		{
			return st;
		}
		if (w->joint < 0 || w->joint >= num_joints)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
					"weight %d joint %d outside 0..%d", i, w->joint,
					num_joints - 1);
		}
		if ((st = MD5_ReadFloat(lex, &w->bias, MD5_MAX_BIAS, "a bias")) != MD5_OK ||
				(st = MD5_ReadVec(lex, w->pos, 3, MD5_MAX_COORD,
					"a weight")) != MD5_OK)
		{
			return st;
		}
	}

	if ((st = MD5_ExpectPunct(lex, '}')) != MD5_OK)
	{
		return st;
	}

	/* Each vertex's weights within the mesh's (the count is known only
	 * now). Both terms are at most their caps, so the sum fits. */
	for (i = 0; i < mesh->num_verts; i++)
	{
		const md5_vert_t *v = &mesh->verts[i];

		if (v->start_weight > mesh->num_weights - v->num_weights)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
					"vertex %d weights %d..%lld past the mesh's %d", i,
					v->start_weight,
					(long long)v->start_weight + v->num_weights - 1,
					mesh->num_weights);
		}
	}

	return MD5_OK;
}

static md5_status_t
MD5_ReadModel(md5_lex_t *lex, md5_model_t *model)
{
	md5_status_t st;
	int i;

	if ((st = MD5_ReadHeader(lex)) != MD5_OK ||
			(st = MD5_ReadCount(lex, "numJoints", 1, MD5_MAX_JOINTS,
				&model->num_joints)) != MD5_OK)
	{
		return st;
	}
	/* Allocated only once both counts are known good. */
	{
		int num_meshes;

		if ((st = MD5_ReadCount(lex, "numMeshes", 1, MD5_MAX_MESHES,
				&num_meshes)) != MD5_OK)
		{
			model->num_joints = 0;
			return st;
		}
		model->joints = MD5_Alloc((size_t)model->num_joints, sizeof(*model->joints));
		model->meshes = MD5_Alloc((size_t)num_meshes, sizeof(*model->meshes));
		if (!model->joints || !model->meshes)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_NOMEM, "out of memory");
		}
		model->num_meshes = num_meshes;
	}

	if ((st = MD5_ExpectWord(lex, "joints")) != MD5_OK ||
			(st = MD5_ExpectPunct(lex, '{')) != MD5_OK)
	{
		return st;
	}
	for (i = 0; i < model->num_joints; i++)
	{
		md5_joint_t *j = &model->joints[i];

		if ((st = MD5_ReadName(lex, j->name, "joint")) != MD5_OK ||
				(st = MD5_ReadInt(lex, &j->parent, "a joint parent")) != MD5_OK ||
				(st = MD5_CheckParent(lex, i, j->parent)) != MD5_OK ||
				(st = MD5_ReadPose(lex, &j->bind)) != MD5_OK)
		{
			return st;
		}
	}
	if ((st = MD5_ExpectPunct(lex, '}')) != MD5_OK)
	{
		return st;
	}

	for (i = 0; i < model->num_meshes; i++)
	{
		if ((st = MD5_ReadMesh(lex, &model->meshes[i], model->num_joints)) != MD5_OK)
		{
			return st;
		}
	}

	return MD5_ExpectEof(lex, "mesh");
}

static int
MD5_Bits(int flags)
{
	int n = 0;

	for (; flags; flags >>= 1)
	{
		n += flags & 1;
	}
	return n;
}

static md5_status_t
MD5_ReadAnimation(md5_lex_t *lex, md5_anim_t *anim)
{
	md5_status_t st;
	int num_frames, num_joints, frame_rate, num_components;
	int i, j, used = 0;
	/* Each frame component's range: MD5_MAX_QUAT for one the flags mark
	 * as a quaternion part, MD5_MAX_COORD for a position. */
	float cap[MD5_MAX_COMPONENTS];

	if ((st = MD5_ReadHeader(lex)) != MD5_OK ||
			(st = MD5_ReadCount(lex, "numFrames", 1, MD5_MAX_FRAMES,
				&num_frames)) != MD5_OK ||
			(st = MD5_ReadCount(lex, "numJoints", 1, MD5_MAX_JOINTS,
				&num_joints)) != MD5_OK ||
			(st = MD5_ReadCount(lex, "frameRate", 1, MD5_MAX_FRAMERATE,
				&frame_rate)) != MD5_OK ||
			(st = MD5_ReadCount(lex, "numAnimatedComponents", 0,
				6 * num_joints, &num_components)) != MD5_OK)
	{
		return st;
	}

	anim->hierarchy = MD5_Alloc((size_t)num_joints, sizeof(*anim->hierarchy));
	anim->baseframe = MD5_Alloc((size_t)num_joints, sizeof(*anim->baseframe));
	anim->bounds = MD5_Alloc((size_t)num_frames, sizeof(*anim->bounds));
	if (!anim->hierarchy || !anim->baseframe || !anim->bounds)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NOMEM, "out of memory");
	}
	if (num_components > 0)
	{
		/* At most MD5_MAX_FRAMES * MD5_MAX_COMPONENTS floats; MD5_Alloc
		 * checks the byte count. */
		anim->components = MD5_Alloc((size_t)num_frames * (size_t)num_components,
				sizeof(*anim->components));
		if (!anim->components)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_NOMEM, "out of memory");
		}
	}
	anim->num_frames = num_frames;
	anim->num_joints = num_joints;
	anim->frame_rate = frame_rate;
	anim->num_components = num_components;

	/* The hierarchy, each joint's components within the frame's. */
	if ((st = MD5_ExpectWord(lex, "hierarchy")) != MD5_OK ||
			(st = MD5_ExpectPunct(lex, '{')) != MD5_OK)
	{
		return st;
	}
	for (i = 0; i < num_joints; i++)
	{
		md5_hier_t *h = &anim->hierarchy[i];

		if ((st = MD5_ReadName(lex, h->name, "joint")) != MD5_OK ||
				(st = MD5_ReadInt(lex, &h->parent, "a joint parent")) != MD5_OK ||
				(st = MD5_CheckParent(lex, i, h->parent)) != MD5_OK ||
				(st = MD5_ReadInt(lex, &h->flags, "joint flags")) != MD5_OK)
		{
			return st;
		}
		if (h->flags < 0 || h->flags > MD5_ANIM_ALL)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
					"joint %d flags %d past the six component bits", i, h->flags);
		}
		if ((st = MD5_ReadInt(lex, &h->start, "a joint's first component")) != MD5_OK)
		{
			return st;
		}
		if (h->start < 0 || h->start > num_components - MD5_Bits(h->flags))
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
					"joint %d components %d..%lld past numAnimatedComponents %d",
					i, h->start, (long long)h->start + MD5_Bits(h->flags) - 1,
					num_components);
		}
		used += MD5_Bits(h->flags);
	}
	if ((st = MD5_ExpectPunct(lex, '}')) != MD5_OK)
	{
		return st;
	}
	if (used != num_components)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_COUNT,
				"numAnimatedComponents %d, the joints' flags use %d",
				num_components, used);
	}

	/* The components in the order MD5_FrameJoints reads them. A component
	 * two joints' ranges share takes the smaller range if either reads it
	 * as a quaternion part. */
	for (j = 0; j < num_components; j++)
	{
		cap[j] = MD5_MAX_COORD;
	}
	for (i = 0; i < num_joints; i++)
	{
		const md5_hier_t *h = &anim->hierarchy[i];
		int bit, k = h->start;

		for (bit = MD5_ANIM_TX; bit <= MD5_ANIM_QZ; bit <<= 1)
		{
			if (h->flags & bit)
			{
				if (bit >= MD5_ANIM_QX)
				{
					cap[k] = MD5_MAX_QUAT;
				}
				k++;
			}
		}
	}

	/* A box for each frame. */
	if ((st = MD5_ExpectWord(lex, "bounds")) != MD5_OK ||
			(st = MD5_ExpectPunct(lex, '{')) != MD5_OK)
	{
		return st;
	}
	for (i = 0; i < num_frames; i++)
	{
		if ((st = MD5_ReadVec(lex, anim->bounds[i][0], 3, MD5_MAX_COORD,
				"a bound")) != MD5_OK ||
				(st = MD5_ReadVec(lex, anim->bounds[i][1], 3, MD5_MAX_COORD,
					"a bound")) != MD5_OK)
		{
			return st;
		}
	}
	if ((st = MD5_ExpectPunct(lex, '}')) != MD5_OK)
	{
		return st;
	}

	/* The base frame, a pose for each joint in its parent's space. */
	if ((st = MD5_ExpectWord(lex, "baseframe")) != MD5_OK ||
			(st = MD5_ExpectPunct(lex, '{')) != MD5_OK)
	{
		return st;
	}
	for (i = 0; i < num_joints; i++)
	{
		if ((st = MD5_ReadPose(lex, &anim->baseframe[i])) != MD5_OK)
		{
			return st;
		}
	}
	if ((st = MD5_ExpectPunct(lex, '}')) != MD5_OK)
	{
		return st;
	}

	/* The frames. A component replaces a position (MD5_MAX_COORD) or a
	 * stored quaternion component (MD5_MAX_QUAT), as in the base frame. */
	for (i = 0; i < num_frames; i++)
	{
		float *c = anim->components ?
			anim->components + (size_t)i * (size_t)num_components : NULL;

		if ((st = MD5_ReadNumbered(lex, "frame", i)) != MD5_OK ||
				(st = MD5_ExpectPunct(lex, '{')) != MD5_OK)
		{
			return st;
		}
		for (j = 0; j < num_components; j++)
		{
			if ((st = MD5_ReadFloat(lex, &c[j], cap[j],
					"a frame component")) != MD5_OK)
			{
				return st;
			}
		}
		if ((st = MD5_ExpectPunct(lex, '}')) != MD5_OK)
		{
			return st;
		}
	}

	return MD5_ExpectEof(lex, "frame");
}

static md5_status_t
MD5_StartParse(const char *buf, size_t len, md5_lex_t *lex, md5_error_t *err)
{
	MD5_ClearError(err);

	if (!buf)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no buffer");
	}
	if (len > MD5_MAX_FILE)
	{
		return MD5_Fail(err, 0, MD5_ERR_COUNT, "file of %zu bytes over %d",
				len, MD5_MAX_FILE);
	}

	lex->p = buf;
	lex->end = buf + len;
	lex->line = 1;
	lex->json = 0;
	lex->err = err;
	return MD5_OK;
}

md5_status_t
MD5_ParseMesh(const char *buf, size_t len, md5_model_t *out, md5_error_t *err)
{
	md5_lex_t lex;
	md5_status_t st;

	if (!out)
	{
		MD5_ClearError(err);
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no model");
	}
	memset(out, 0, sizeof(*out));

	if ((st = MD5_StartParse(buf, len, &lex, err)) != MD5_OK)
	{
		return st;
	}

	st = MD5_ReadModel(&lex, out);
	if (st != MD5_OK)
	{
		MD5_FreeModel(out);
	}
	return st;
}

md5_status_t
MD5_ParseAnim(const char *buf, size_t len, md5_anim_t *out, md5_error_t *err)
{
	md5_lex_t lex;
	md5_status_t st;

	if (!out)
	{
		MD5_ClearError(err);
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no animation");
	}
	memset(out, 0, sizeof(*out));

	if ((st = MD5_StartParse(buf, len, &lex, err)) != MD5_OK)
	{
		return st;
	}

	st = MD5_ReadAnimation(&lex, out);
	if (st != MD5_OK)
	{
		MD5_FreeAnim(out);
	}
	return st;
}

/* After an entry of a JSON object: *more is 1 for ',' and 0 for '}'. */
static md5_status_t
MD5_ReadMore(md5_lex_t *lex, int *more)
{
	md5_tok_t tok;
	md5_status_t st = MD5_NextNotEof(lex, &tok, "',' or '}'");

	if (st != MD5_OK)
	{
		return st;
	}
	if (tok.kind != MD5_TOK_PUNCT || (tok.s[0] != ',' && tok.s[0] != '}'))
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_SYNTAX,
				"expected ',' or '}', found '%.*s'", MD5_ShowLen(&tok), tok.s);
	}

	*more = tok.s[0] == ',';
	return MD5_OK;
}

/* '{', and whether the object it opens has an entry: "{ }" is read whole. */
static md5_status_t
MD5_OpenObject(md5_lex_t *lex, int *more)
{
	md5_lex_t ahead;
	md5_tok_t tok;
	md5_status_t st;

	if ((st = MD5_ExpectPunct(lex, '{')) != MD5_OK)
	{
		return st;
	}

	ahead = *lex;
	if ((st = MD5_NextNotEof(&ahead, &tok, "a name or '}'")) != MD5_OK)
	{
		return st;
	}

	*more = tok.kind != MD5_TOK_PUNCT || tok.s[0] != '}';
	if (!*more)
	{
		*lex = ahead;
	}
	return MD5_OK;
}

/* A quoted frame number below num_frames: digits alone. */
static md5_status_t
MD5_ReadFrameKey(md5_lex_t *lex, int num_frames, int *out)
{
	char name[MD5_MAX_NAME];
	md5_status_t st = MD5_ReadName(lex, name, "frame number");
	const char *p = name;
	int n = 0;

	if (st != MD5_OK)
	{
		return st;
	}

	/* num_frames is at most MD5_MAX_FRAMES, so n stays small. */
	for (; *p >= '0' && *p <= '9' && n < num_frames; p++)
	{
		n = n * 10 + (*p - '0');
	}
	if (p == name || (*p && n < num_frames))
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
				"not a frame number: '%.24s'", name);
	}
	if (n >= num_frames)
	{
		return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
				"frame '%.24s' outside 0..%d", name, num_frames - 1);
	}

	*out = n;
	return MD5_OK;
}

/* { "joint": { "frame": scale, ... }, ... }. An entry not read yet is -1. */
static md5_status_t
MD5_ReadScale(md5_lex_t *lex, const md5_anim_t *anim, md5_scale_t *out)
{
	const size_t n = (size_t)anim->num_frames * (size_t)anim->num_joints;
	char seen[MD5_MAX_JOINTS] = { 0 };
	md5_status_t st;
	int joints, frames;
	size_t i;

	out->scale = MD5_Alloc(n, sizeof(float));
	if (!out->scale)
	{
		return MD5_Fail(lex->err, 0, MD5_ERR_NOMEM, "out of memory");
	}
	out->num_frames = anim->num_frames;
	out->num_joints = anim->num_joints;
	for (i = 0; i < n; i++)
	{
		out->scale[i] = -1;
	}

	for (st = MD5_OpenObject(lex, &joints); st == MD5_OK && joints;
			st = MD5_ReadMore(lex, &joints))
	{
		char name[MD5_MAX_NAME];
		int j;

		if ((st = MD5_ReadName(lex, name, "joint")) != MD5_OK)
		{
			return st;
		}
		for (j = 0; j < anim->num_joints &&
				strcmp(anim->hierarchy[j].name, name) != 0; j++)
		{
		}
		if (j == anim->num_joints)
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_MISMATCH,
					"no joint '%.24s' in the animation", name);
		}
		if (seen[j])
		{
			return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
					"joint '%.24s' named twice", name);
		}
		seen[j] = 1;

		if ((st = MD5_ExpectPunct(lex, ':')) != MD5_OK)
		{
			return st;
		}
		for (st = MD5_OpenObject(lex, &frames); st == MD5_OK && frames;
				st = MD5_ReadMore(lex, &frames))
		{
			float *s;
			int f;

			if ((st = MD5_ReadFrameKey(lex, anim->num_frames, &f)) != MD5_OK)
			{
				return st;
			}
			s = &out->scale[(size_t)f * (size_t)anim->num_joints + (size_t)j];
			if (*s >= 0)
			{
				return MD5_Fail(lex->err, lex->line, MD5_ERR_INDEX,
						"frame %d given twice for joint '%.24s'", f, name);
			}
			if ((st = MD5_ExpectPunct(lex, ':')) != MD5_OK ||
					(st = MD5_ReadFloat(lex, s, MD5_MAX_SCALE,
						"a scale")) != MD5_OK)
			{
				return st;
			}
			if (*s < 0)
			{
				return MD5_Fail(lex->err, lex->line, MD5_ERR_NUMBER,
						"a scale below 0");
			}
		}
		if (st != MD5_OK)
		{
			return st;
		}
	}
	if (st != MD5_OK)
	{
		return st;
	}

	for (i = 0; i < n; i++)
	{
		if (out->scale[i] < 0)
		{
			out->scale[i] = 1;
		}
	}

	return MD5_ExpectEof(lex, "joint");
}

md5_status_t
MD5_ParseScale(const char *buf, size_t len, const md5_anim_t *anim,
		md5_scale_t *out, md5_error_t *err)
{
	md5_lex_t lex;
	md5_status_t st;

	if (!out || !anim)
	{
		MD5_ClearError(err);
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no animation or no output");
	}
	memset(out, 0, sizeof(*out));

	if ((st = MD5_StartParse(buf, len, &lex, err)) != MD5_OK)
	{
		return st;
	}
	lex.json = 1;

	st = MD5_ReadScale(&lex, anim, out);
	if (st != MD5_OK)
	{
		MD5_FreeScale(out);
	}
	return st;
}

void
MD5_FreeScale(md5_scale_t *scale)
{
	if (!scale)
	{
		return;
	}

	free(scale->scale);
	memset(scale, 0, sizeof(*scale));
}

void
MD5_FreeModel(md5_model_t *model)
{
	int i;

	if (!model)
	{
		return;
	}

	if (model->meshes)
	{
		for (i = 0; i < model->num_meshes; i++)
		{
			free(model->meshes[i].verts);
			free(model->meshes[i].tris);
			free(model->meshes[i].weights);
		}
	}
	free(model->meshes);
	free(model->joints);
	memset(model, 0, sizeof(*model));
}

void
MD5_FreeAnim(md5_anim_t *anim)
{
	if (!anim)
	{
		return;
	}

	free(anim->hierarchy);
	free(anim->bounds);
	free(anim->baseframe);
	free(anim->components);
	memset(anim, 0, sizeof(*anim));
}

md5_status_t
MD5_CheckPair(const md5_model_t *model, const md5_anim_t *anim, md5_error_t *err)
{
	int i;

	MD5_ClearError(err);

	if (!model || !anim)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no model or animation");
	}
	if (model->num_joints != anim->num_joints)
	{
		return MD5_Fail(err, 0, MD5_ERR_MISMATCH,
				"joint count %d in the mesh, %d in the animation",
				model->num_joints, anim->num_joints);
	}
	for (i = 0; i < model->num_joints; i++)
	{
		if (strcmp(model->joints[i].name, anim->hierarchy[i].name) != 0)
		{
			return MD5_Fail(err, 0, MD5_ERR_MISMATCH,
					"joint %d name differs", i);
		}
		if (model->joints[i].parent != anim->hierarchy[i].parent)
		{
			return MD5_Fail(err, 0, MD5_ERR_MISMATCH,
					"joint %d parent %d in the mesh, %d in the animation", i,
					model->joints[i].parent, anim->hierarchy[i].parent);
		}
	}
	return MD5_OK;
}

md5_status_t
MD5_BindPose(const md5_model_t *model, md5_pose_t *out, int capacity,
		md5_error_t *err)
{
	int i;

	MD5_ClearError(err);

	if (!model || !out || capacity < model->num_joints)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no model or too small an output");
	}
	for (i = 0; i < model->num_joints; i++)
	{
		out[i] = model->joints[i].bind;
		out[i].scale = 1;
	}
	return MD5_OK;
}

/* a * b, Hamilton's product. */
static void
MD5_QuatMul(const float a[4], const float b[4], float out[4])
{
	out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

static void
MD5_QuatNormalize(float q[4])
{
	float len = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);

	if (len > 0)
	{
		float s = 1.0f / len;

		q[0] *= s;
		q[1] *= s;
		q[2] *= s;
		q[3] *= s;
	}
}

/* v turned by the unit quaternion q: q v q*. */
static void
MD5_QuatRotate(const float q[4], const float v[3], float out[3])
{
	float t[3], c[3];

	t[0] = 2 * (q[1] * v[2] - q[2] * v[1]);
	t[1] = 2 * (q[2] * v[0] - q[0] * v[2]);
	t[2] = 2 * (q[0] * v[1] - q[1] * v[0]);
	c[0] = q[1] * t[2] - q[2] * t[1];
	c[1] = q[2] * t[0] - q[0] * t[2];
	c[2] = q[0] * t[1] - q[1] * t[0];
	out[0] = v[0] + q[3] * t[0] + c[0];
	out[1] = v[1] + q[3] * t[1] + c[1];
	out[2] = v[2] + q[3] * t[2] + c[2];
}

md5_status_t
MD5_FrameJoints(const md5_anim_t *anim, int frame, md5_pose_t *out,
		int capacity, md5_error_t *err)
{
	const float *c;
	int i;

	MD5_ClearError(err);

	if (!anim || !out || capacity < anim->num_joints)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no animation or too small an output");
	}
	if (frame < 0 || frame >= anim->num_frames)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG, "frame %d outside 0..%d", frame,
				anim->num_frames - 1);
	}

	c = anim->components ?
		anim->components + (size_t)frame * (size_t)anim->num_components : NULL;

	for (i = 0; i < anim->num_joints; i++)
	{
		const md5_hier_t *h = &anim->hierarchy[i];
		const md5_pose_t *base = &anim->baseframe[i];
		float pos[3], q[3], orient[4];
		int k = h->start;

		pos[0] = base->pos[0];
		pos[1] = base->pos[1];
		pos[2] = base->pos[2];
		q[0] = base->orient[0];
		q[1] = base->orient[1];
		q[2] = base->orient[2];

		/* The parser held start + the flags' bits within the frame. */
		if (h->flags & MD5_ANIM_TX)
		{
			pos[0] = c[k++];
		}
		if (h->flags & MD5_ANIM_TY)
		{
			pos[1] = c[k++];
		}
		if (h->flags & MD5_ANIM_TZ)
		{
			pos[2] = c[k++];
		}
		if (h->flags & MD5_ANIM_QX)
		{
			q[0] = c[k++];
		}
		if (h->flags & MD5_ANIM_QY)
		{
			q[1] = c[k++];
		}
		if (h->flags & MD5_ANIM_QZ)
		{
			q[2] = c[k++];
		}

		MD5_CompleteQuat(q, orient);
		out[i].scale = 1;

		if (h->parent < 0)
		{
			memcpy(out[i].pos, pos, sizeof(pos));
			memcpy(out[i].orient, orient, sizeof(orient));
		}
		else
		{
			/* The parser held the parent to an earlier joint, which
			 * is in model space by now. */
			const md5_pose_t *p = &out[h->parent];
			float turned[3];

			MD5_QuatRotate(p->orient, pos, turned);
			out[i].pos[0] = p->pos[0] + turned[0];
			out[i].pos[1] = p->pos[1] + turned[1];
			out[i].pos[2] = p->pos[2] + turned[2];
			MD5_QuatMul(p->orient, orient, out[i].orient);
			MD5_QuatNormalize(out[i].orient);
		}
	}

	return MD5_OK;
}

md5_status_t
MD5_ScaleJoints(const md5_scale_t *scale, int frame, md5_pose_t *joints,
		int num_joints, md5_error_t *err)
{
	int j;

	MD5_ClearError(err);

	if (!scale || !scale->scale || !joints || num_joints != scale->num_joints ||
			frame < 0 || frame >= scale->num_frames)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG,
				"no scales, or frame %d or %d joints outside them", frame,
				num_joints);
	}
	for (j = 0; j < num_joints; j++)
	{
		joints[j].scale =
			scale->scale[(size_t)frame * (size_t)num_joints + (size_t)j];
	}
	return MD5_OK;
}

void
MD5_PoseMatrix(const md5_pose_t *pose, float m[3][4])
{
	float x = pose->orient[0], y = pose->orient[1];
	float z = pose->orient[2], w = pose->orient[3];

	m[0][0] = 1 - 2 * (y * y + z * z);
	m[0][1] = 2 * (x * y - w * z);
	m[0][2] = 2 * (x * z + w * y);
	m[0][3] = pose->pos[0];
	m[1][0] = 2 * (x * y + w * z);
	m[1][1] = 1 - 2 * (x * x + z * z);
	m[1][2] = 2 * (y * z - w * x);
	m[1][3] = pose->pos[1];
	m[2][0] = 2 * (x * z - w * y);
	m[2][1] = 2 * (y * z + w * x);
	m[2][2] = 1 - 2 * (x * x + y * y);
	m[2][3] = pose->pos[2];
}

md5_status_t
MD5_SkinMesh(const md5_model_t *model, int mesh, const md5_pose_t *joints,
		int num_joints, float *positions, float *normals, int capacity,
		md5_error_t *err)
{
	const md5_mesh_t *m;
	int i, j;

	MD5_ClearError(err);

	if (!model || !joints || !positions || !normals)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG, "no model, joints or output");
	}
	if (mesh < 0 || mesh >= model->num_meshes)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG, "mesh %d outside 0..%d", mesh,
				model->num_meshes - 1);
	}
	m = &model->meshes[mesh];
	if (num_joints < model->num_joints || capacity < m->num_verts)
	{
		return MD5_Fail(err, 0, MD5_ERR_ARG,
				"%d joints for %d, room for %d vertices of %d", num_joints,
				model->num_joints, capacity, m->num_verts);
	}

	/* Positions: the biased sum of each weight in its joint's frame. The
	 * parser held every weight range and joint to the model's. */
	for (i = 0; i < m->num_verts; i++)
	{
		const md5_vert_t *v = &m->verts[i];
		float *p = positions + 3 * i;

		p[0] = p[1] = p[2] = 0;
		for (j = 0; j < v->num_weights; j++)
		{
			const md5_weight_t *w = &m->weights[v->start_weight + j];
			const md5_pose_t *jt = &joints[w->joint];
			const float at[3] = { w->pos[0] * jt->scale,
				w->pos[1] * jt->scale, w->pos[2] * jt->scale };
			float turned[3];

			MD5_QuatRotate(jt->orient, at, turned);
			p[0] += w->bias * (jt->pos[0] + turned[0]);
			p[1] += w->bias * (jt->pos[1] + turned[1]);
			p[2] += w->bias * (jt->pos[2] + turned[2]);
		}
	}

	/* Normals: each triangle's (c - a) x (b - a), whose length is twice
	 * its area, added to its three vertices, then made unit. Doom 3's
	 * triangles wind clockwise seen from outside (198 of the 200 meshes
	 * of the player's re-release copy have a negative signed volume
	 * under (b - a) x (c - a), docs/runbook/TASK268.md), so this is
	 * the outward normal. */
	memset(normals, 0, sizeof(float) * 3 * (size_t)m->num_verts);
	for (i = 0; i < m->num_tris; i++)
	{
		const float *a = positions + 3 * m->tris[i][0];
		const float *b = positions + 3 * m->tris[i][1];
		const float *c = positions + 3 * m->tris[i][2];
		float e1[3], e2[3], n[3];

		for (j = 0; j < 3; j++)
		{
			e1[j] = b[j] - a[j];
			e2[j] = c[j] - a[j];
		}
		n[0] = e2[1] * e1[2] - e2[2] * e1[1];
		n[1] = e2[2] * e1[0] - e2[0] * e1[2];
		n[2] = e2[0] * e1[1] - e2[1] * e1[0];
		for (j = 0; j < 3; j++)
		{
			float *out = normals + 3 * m->tris[i][j];

			out[0] += n[0];
			out[1] += n[1];
			out[2] += n[2];
		}
	}
	/* The length in double: a sum of many large triangles' normals can
	 * have a squared length past float's range, which would make the
	 * length inf and the normal (0, 0, 0). */
	for (i = 0; i < m->num_verts; i++)
	{
		float *n = normals + 3 * i;
		double x = n[0], y = n[1], z = n[2];
		double len = sqrt(x * x + y * y + z * z);

		if (isfinite(len) && len > 0)
		{
			n[0] = (float)(x / len);
			n[1] = (float)(y / len);
			n[2] = (float)(z / len);
		}
		else
		{
			n[0] = 0;
			n[1] = 0;
			n[2] = 1;
		}
	}

	return MD5_OK;
}
