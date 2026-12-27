/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * Connectionless server packets (src/server/sv_conless.c): what anyone
 * on the network can send a server before connecting. Packets go in and
 * replies come back over the engine's in-memory loopback (NA_LOOPBACK in
 * src/backends/unix/network.c), so no socket is opened.
 *
 * Not covered: "connect" with the right protocol version allocates a
 * client and calls into the game module, which the suite does not load;
 * replies to non-loopback addresses need a socket.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/server/header/server.h"

/* Public in sv_conless.c; sv_main.c declares it locally the same way. */
void SV_ConnectionlessPacket(void);

static byte inbuf[MAX_MSGLEN];
static byte replybuf[MAX_MSGLEN];

/* Delivers one out-of-band packet from the loopback client. */
static void
client_sends(const char *text)
{
	SZ_Init(&net_message, inbuf, sizeof(inbuf));
	MSG_WriteLong(&net_message, -1);
	SZ_Print(&net_message, text);
	memset(&net_from, 0, sizeof(net_from));
	net_from.type = NA_LOOPBACK;
	SV_ConnectionlessPacket();
}

/* Appends every reply waiting for the client, escaped, to pin. */
static int
drain_replies(t_text_t *pin)
{
	sizebuf_t reply;
	netadr_t from;
	int n = 0;

	SZ_Init(&reply, replybuf, sizeof(replybuf));

	while (NET_GetPacket(NS_CLIENT, &from, &reply))
	{
		int i;

		t_text_printf(pin, "  reply: ");

		for (i = 0; i < reply.cursize; i++)
		{
			unsigned char c = reply.data[i];

			if (c == '\n')
			{
				t_text_printf(pin, "\\n");
			}
			else if (c < 32 || c > 126)
			{
				t_text_printf(pin, "\\x%02x", c);
			}
			else
			{
				t_text_printf(pin, "%c", c);
			}
		}

		t_text_printf(pin, "\n");
		n++;
	}

	return n;
}

TEST(sv_connectionless_packets)
{
	t_text_t pin = {0};
	client_t *saved_clients = svs.clients;
	static client_t clients[2];
	static const char *packets[] = {
		"ping",
		"ack",
		"info 34",
		"info 33",
		"status",
		"connect 33 1234 0 \"\\name\\x\"",
		"rcon",
		"rcon wrong echo hi",
		"rcon secretx echo hi",
		"rcon secre echo hi",
		"rcon secret echo hi there",
		"rcon secret set t_rcon_set 7",
		"nonsense with args",
		"",
	};
	size_t i;

	/* A server with two free client slots and a known hostname. */
	memset(clients, 0, sizeof(clients));
	svs.clients = clients;
	Cvar_FullSet("maxclients", "2", CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_Set("hostname", "testserver");
	Cvar_Set("rcon_password", "secret");
	{
		/* Drop anything an earlier test left on the loopback. */
		t_text_t junk = {0};

		drain_replies(&junk);
		t_text_free(&junk);
	}

	for (i = 0; i < sizeof(packets) / sizeof(packets[0]); i++)
	{
		const char *con;

		t_text_printf(&pin, "packet \"%s\":\n", packets[i]);
		t_console_reset();
		client_sends(packets[i]);
		drain_replies(&pin);

		/* Console lines the server printed, if any (read before
		   re-arming the capture, which clears its buffer). */
		con = t_console();
		t_console_rearm();

		while (*con)
		{
			size_t len = strcspn(con, "\n");

			if (len)
			{
				t_text_printf(&pin, "  console: %.*s\n", (int)len, con);
			}

			con += len;

			if (*con)
			{
				con++;
			}
		}
	}

	T_EQ_STR(Cvar_VariableString("t_rcon_set"), "7");

	/* getchallenge: the number is random, the shape is not. */
	{
		sizebuf_t reply;
		netadr_t from;
		int challenge = -1;
		char tail[8] = "";

		client_sends("getchallenge");
		SZ_Init(&reply, replybuf, sizeof(replybuf));
		T_REQUIRE(NET_GetPacket(NS_CLIENT, &from, &reply));
		MSG_BeginReading(&reply);
		T_EQ_INT(MSG_ReadLong(&reply), -1);
		T_EQ_INT(sscanf(MSG_ReadStringLine(&reply), "challenge %d %7s", &challenge, tail), 2);
		T_CHECK(challenge >= 0 && challenge <= 0x7fff);
		T_EQ_STR(tail, "p=34");

		/* The same address gets the same challenge again. */
		client_sends("getchallenge");
		SZ_Init(&reply, replybuf, sizeof(replybuf));
		T_REQUIRE(NET_GetPacket(NS_CLIENT, &from, &reply));
		MSG_BeginReading(&reply);
		MSG_ReadLong(&reply);
		{
			int again = -2;

			sscanf(MSG_ReadStringLine(&reply), "challenge %d", &again);
			T_EQ_INT(again, challenge);
		}
	}

	svs.clients = saved_clients;
	Cvar_Set("rcon_password", "");
	Cvar_FullSet("maxclients", "1", CVAR_SERVERINFO | CVAR_LATCH);

	t_pin("sv-connectionless", pin.data);
	t_text_free(&pin);
}

/*
 * Receive-buffer bounds (FIX26, FIX33). The buffers below are filled
 * with a known byte past the received data, so a read beyond cursize
 * shows up in the result instead of depending on stray memory.
 */

#define BOUND_FILL 'Z'

static int think_calls;
static int disconnect_calls;

static void
fake_think(edict_t *ent, usercmd_t *cmd)
{
	(void)ent;
	(void)cmd;
	think_calls++;
}

static void
fake_disconnect(edict_t *ent)
{
	(void)ent;
	disconnect_calls++;
}

/*
 * Runs one clc_move through SV_ExecuteClientMessage for a spawned
 * client. The whole move is laid out in a buffer filled with BOUND_FILL
 * and its checksum is computed over the complete body; cursize says how
 * much of it was "received". Returns the number of ClientThink calls.
 */
static int
run_move(int cursize)
{
	static edict_t edicts[4];
	static client_t clients[2];
	static game_export_t fake_ge;
	static byte buf[MAX_MSGLEN];
	game_export_t *saved_ge = ge;
	client_t *saved_clients = svs.clients;
	client_t *saved_sv_client = sv_client;
	int i;

	memset(clients, 0, sizeof(clients));
	memset(&fake_ge, 0, sizeof(fake_ge));
	fake_ge.edicts = edicts;
	fake_ge.edict_size = sizeof(edicts[0]);
	fake_ge.ClientThink = fake_think;
	fake_ge.ClientDisconnect = fake_disconnect;
	ge = &fake_ge;
	svs.clients = clients;
	clients[0].state = cs_spawned;
	clients[0].netchan.incoming_sequence = 5;
	clients[0].lastframe = -1;
	SZ_Init(&clients[0].netchan.message, replybuf, sizeof(replybuf));
	think_calls = 0;
	disconnect_calls = 0;

	/* clc_move, checksum, lastframe, three minimal delta usercmds
	   (bits 0, msec, lightlevel): 15 bytes. */
	memset(buf, BOUND_FILL, sizeof(buf));
	buf[0] = clc_move;
	memset(buf + 2, 0, 4);

	for (i = 0; i < 3; i++)
	{
		buf[6 + i * 3] = 0;
		buf[7 + i * 3] = 10;
		buf[8 + i * 3] = 0;
	}

	buf[1] = COM_BlockSequenceCRCByte(buf + 2, 15 - 2,
			clients[0].netchan.incoming_sequence);

	SZ_Init(&net_message, buf, sizeof(buf));
	net_message.cursize = cursize;
	MSG_BeginReading(&net_message);
	SV_ExecuteClientMessage(&clients[0]);

	ge = saved_ge;
	svs.clients = saved_clients;
	sv_client = saved_sv_client;

	return think_calls;
}

TEST(sv_clc_move_bounds)
{
	int n;

	/* A complete move runs once and the client stays. */
	T_EQ_INT(run_move(15), 1);
	T_EQ_INT(disconnect_calls, 0);

	/* Cut short at every length from the checksum byte on: nothing
	   runs. The checksum would match if it covered the bytes past
	   cursize, so passing shows it does not. The client is dropped,
	   as for any other read past the end. */
	for (n = 2; n < 15; n++)
	{
		T_EQ_INT(run_move(n), 0);
		T_EQ_INT(disconnect_calls, 1);
	}
}

/* Sends "rcon ..." the way the receive path does: no terminator, the
   rest of the buffer holds other data. */
static void
rcon_sends(const char *text)
{
	memset(inbuf, BOUND_FILL, sizeof(inbuf));
	SZ_Init(&net_message, inbuf, sizeof(inbuf));
	MSG_WriteLong(&net_message, -1);
	SZ_Print(&net_message, text);
	/* SZ_Print stores a terminator and counts it; drop it. */
	net_message.data[net_message.cursize - 1] = BOUND_FILL;
	net_message.cursize--;
	memset(&net_from, 0, sizeof(net_from));
	net_from.type = NA_LOOPBACK;
	SV_ConnectionlessPacket();
}

TEST(sv_rcon_log_line)
{
	t_text_t junk = {0};
	sizebuf_t reply;
	netadr_t from;

	Cvar_Set("rcon_password", "hunter2pw");
	drain_replies(&junk);
	t_text_free(&junk);

	/* Correct password: names the sender and the command, not the
	   password, and nothing from past the received data. */
	t_console_reset();
	rcon_sends("rcon hunter2pw echo hello");
	T_CONSOLE_HAS("Rcon from [0.0.0.0]:0");
	T_CONSOLE_HAS("echo hello");
	T_CHECK(strstr(t_console(), "hunter2pw") == NULL);
	T_CHECK(strchr(t_console(), BOUND_FILL) == NULL);
	t_console_rearm();

	/* The command ran and its output went back to the sender. */
	memset(replybuf, 0, sizeof(replybuf));
	SZ_Init(&reply, replybuf, sizeof(replybuf));
	T_REQUIRE(NET_GetPacket(NS_CLIENT, &from, &reply));
	T_CHECK(strstr((char *)reply.data + 4, "hello") != NULL);

	/* Wrong password: the attempt is logged without what was supplied. */
	t_console_reset();
	rcon_sends("rcon hunter2px echo hello");
	T_CONSOLE_HAS("Bad rcon from [0.0.0.0]:0");
	T_CHECK(strstr(t_console(), "hunter2") == NULL);
	T_CHECK(strstr(t_console(), "echo") == NULL);
	T_CHECK(strchr(t_console(), BOUND_FILL) == NULL);
	t_console_rearm();

	/* No arguments at all, long tail of fill. */
	t_console_reset();
	rcon_sends("rcon");
	T_CHECK(strchr(t_console(), BOUND_FILL) == NULL);
	t_console_rearm();

	drain_replies(&junk);
	t_text_free(&junk);
	Cvar_Set("rcon_password", "");
}

/*
 * The engine's "ip" pair in the connecting client's userinfo
 * (SV_SetConnectIP, sv_conless.c): the game reads the first "ip" pair,
 * so the engine's must be the only one, or the connect refused.
 */
/* Number of pairs in an info string whose key is exactly key. */
static int
count_pairs(const char *info, const char *key)
{
	char copy[MAX_INFO_STRING * 2];
	char *tok;
	char *save = NULL;
	int n = 0;
	int is_key = 1;

	Q_strlcpy(copy, info, sizeof(copy));

	for (tok = strtok_r(copy, "\\", &save); tok; tok = strtok_r(NULL, "\\", &save))
	{
		if (is_key && !strcmp(tok, key))
		{
			n++;
		}

		is_key = !is_key;
	}

	return n;
}

/* Fills info with a "\pad\xxx" pair so the whole string is len long. */
static void
padded_userinfo(char *info, size_t len)
{
	memcpy(info, "\\pad\\", 5);
	memset(info + 5, 'x', len - 5);
	info[len] = '\0';
}

TEST(sv_connect_ip_pair)
{
	char info[MAX_INFO_STRING];

	/* No ip key: exactly the source address. */
	Q_strlcpy(info, "\\name\\bob\\skin\\male/grunt", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");
	T_EQ_STR(Info_ValueForKey(info, "name"), "bob");

	/* One forged pair: replaced. */
	Q_strlcpy(info, "\\ip\\9.9.9.9\\name\\bob", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");
	T_EQ_STR(Info_ValueForKey(info, "name"), "bob");

	/* Two forged pairs: first and last. */
	Q_strlcpy(info, "\\ip\\9.9.9.9\\name\\bob\\ip\\8.8.8.8", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");

	/* Two forged pairs: first and middle of three. */
	Q_strlcpy(info, "\\ip\\9.9.9.9\\ip\\7.7.7.7\\name\\bob\\ip\\8.8.8.8", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");

	/* Three: the middle one is the last of several. */
	Q_strlcpy(info, "\\name\\bob\\ip\\9.9.9.9\\ip\\7.7.7.7\\ip\\8.8.8.8\\skin\\x", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");
	T_EQ_STR(Info_ValueForKey(info, "skin"), "x");

	/* A key with no value, and one with an empty value. */
	Q_strlcpy(info, "\\ip\\\\name\\bob\\ip", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");

	/* Info_ValueForKey and Info_RemoveKey compare keys case-sensitively,
	   so "IP" is another key: the game never reads it, and it stays. */
	Q_strlcpy(info, "\\IP\\9.9.9.9\\name\\bob", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");
	T_EQ_STR(Info_ValueForKey(info, "IP"), "9.9.9.9");

	/* A userinfo the game would not read the engine's pair from is
	   refused: a bare key at the end, a trailing backslash, an odd token
	   count. */
	Q_strlcpy(info, "\\name\\bob\\x", sizeof(info));
	T_CHECK(!SV_SetConnectIP(info, "1.2.3.4"));
	Q_strlcpy(info, "\\name\\bob\\", sizeof(info));
	T_CHECK(!SV_SetConnectIP(info, "1.2.3.4"));
	Q_strlcpy(info, "\\name\\bob\\skin", sizeof(info));
	T_CHECK(!SV_SetConnectIP(info, "1.2.3.4"));

	/* A longer key that starts with "ip" is not an ip pair. */
	Q_strlcpy(info, "\\ipx\\keep\\name\\bob", sizeof(info));
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_STR(Info_ValueForKey(info, "ipx"), "keep");
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");
}

TEST(sv_connect_ip_length)
{
	char info[MAX_INFO_STRING];
	size_t pair = strlen("\\ip\\1.2.3.4");

	/* The engine's pair still fits: accepted, and the string is full. */
	padded_userinfo(info, MAX_INFO_STRING - 1 - pair);
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT((int)strlen(info), MAX_INFO_STRING - 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");
	T_EQ_INT(count_pairs(info, "ip"), 1);

	/* One byte longer: refused, with no ip pair left in the string. */
	padded_userinfo(info, MAX_INFO_STRING - pair);
	T_CHECK(!SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 0);

	/* A forged pair is removed first, which makes the room. */
	padded_userinfo(info, MAX_INFO_STRING - 1 - pair - 1);
	strcat(info, "\\ip\\9");
	T_EQ_INT((int)strlen(info), MAX_INFO_STRING - 1 - pair + 4);
	T_CHECK(SV_SetConnectIP(info, "1.2.3.4"));
	T_EQ_INT(count_pairs(info, "ip"), 1);
	T_EQ_STR(Info_ValueForKey(info, "ip"), "1.2.3.4");
}

/*
 * The refusal in SVC_DirectConnect: a connect whose userinfo cannot carry
 * the engine's "ip" pair gets one reply, the refusal, and no client slot.
 * Reached through the loopback, which skips the challenge check.
 */
TEST(sv_connect_ip_refusal_reply)
{
	t_text_t pin = {0};
	t_text_t junk = {0};
	client_t *saved_clients = svs.clients;
	static client_t clients[2];
	int i;
	int used = 0;

	memset(clients, 0, sizeof(clients));
	svs.clients = clients;
	Cvar_FullSet("maxclients", "2", CVAR_SERVERINFO | CVAR_LATCH);
	drain_replies(&junk);
	t_text_free(&junk);

	client_sends("connect 34 1 1 \"\\name\\bob\\x\"");
	T_EQ_INT(drain_replies(&pin), 1);
	T_CHECK(pin.data && strstr(pin.data, "print\\nBad userinfo string.\\n") != NULL);
	t_text_free(&pin);

	for (i = 0; i < 2; i++)
	{
		used += clients[i].state != cs_free;
	}

	T_EQ_INT(used, 0);
	svs.clients = saved_clients;
}

/*
 * The game module's AddCommandString: a level name from map data must
 * only name a level. ExitLevel builds "gamemap \"<changemap>\"\n"; a
 * newline, or a ';' outside quotes, inside the name would otherwise
 * start a second command. SV_GameAddCommandString refuses such text
 * whole, using Cbuf_Execute's own split rule.
 */
static void
fix160_probe(void)
{
	Com_Printf("probe %s\n", Cmd_Argc() > 1 ? Cmd_Argv(1) : "");
}

static void
fix160_gamemap(void)
{
	Com_Printf("mapname %s\n", Cmd_Argv(1));
}

static void
fix160_run(const char *text)
{
	t_console_reset();
	SV_GameAddCommandString(text);
	Cbuf_Execute();
}

TEST(sv_game_command_text_never_adds_a_command)
{
	Cmd_AddCommand("t_probe", fix160_probe);
	Cmd_AddCommand("t_gamemap", fix160_gamemap);

	/* The stock shape still reaches the buffer as one line. */
	fix160_run("t_gamemap \"base2\"\n");
	T_CONSOLE_HAS("mapname base2");
	T_CHECK(strstr(t_console(), "probe") == NULL);
	T_CHECK(strstr(t_console(), "refused") == NULL);

	/* An embedded newline, as ED_NewString makes from "\n" in a map
	   key, runs nothing at all. */
	fix160_run("t_gamemap \"base2\nt_probe\n\"\n");
	T_CHECK(strstr(t_console(), "probe ") == NULL);
	T_CHECK(strstr(t_console(), "mapname") == NULL);
	T_CONSOLE_HAS("refused command text");

	/* A quote closed by map data, then ';' outside quotes. */
	fix160_run("t_gamemap \"base2\";t_probe;\"\"\n");
	T_CHECK(strstr(t_console(), "probe ") == NULL);
	T_CHECK(strstr(t_console(), "mapname") == NULL);
	T_CONSOLE_HAS("refused command text");

	/* A bare ';'. */
	fix160_run("t_gamemap base2;t_probe\n");
	T_CHECK(strstr(t_console(), "probe ") == NULL);
	T_CHECK(strstr(t_console(), "mapname") == NULL);
	T_CONSOLE_HAS("refused command text");

	/* A ';' inside quotes is an argument, not a split. */
	fix160_run("t_gamemap \"a;b\"\n");
	T_CONSOLE_HAS("mapname a;b");
	T_CHECK(strstr(t_console(), "refused") == NULL);

	/* CRLF is not a split point for Cbuf_Execute: it runs as on main. */
	fix160_run("t_gamemap \"base2\"\r\n");
	T_CONSOLE_HAS("mapname base2");
	T_CHECK(strstr(t_console(), "refused") == NULL);

	/* addon batch text, refused since FIX160: more than one command. */
	fix160_run("t_gamemap a;t_gamemap b\n");
	T_CHECK(strstr(t_console(), "mapname") == NULL);
	T_CONSOLE_HAS("refused command text");

	/* addon batch text, refused since FIX160: a newline before the end. */
	fix160_run("t_gamemap a\nt_gamemap b\n");
	T_CHECK(strstr(t_console(), "mapname") == NULL);
	T_CONSOLE_HAS("refused command text");

	/* addon batch text, refused since FIX160: a trailing ';'. */
	fix160_run("t_gamemap a;\n");
	T_CHECK(strstr(t_console(), "mapname") == NULL);
	T_CONSOLE_HAS("refused command text");

	Cmd_RemoveCommand("t_probe");
	Cmd_RemoveCommand("t_gamemap");
}

/*
 * A line the game builds from several calls, then a line of someone
 * else's. No piece of a refused line may run as a command (FIX274).
 */
static void
t274_pieces(const char *a, const char *b, const char *c)
{
	const char *const pieces[] = {a, b, c};
	int i;

	sv.framenum++;
	t_console_reset();

	for (i = 0; i < 3; i++)
	{
		if (pieces[i])
		{
			SV_GameAddCommandString(pieces[i]);
		}
	}

	Cbuf_AddText("t_gamemap \"next;t_probe\"\n");
	Cbuf_Execute();
	T_CONSOLE_HAS("mapname next;t_probe\n");
	T_CHECK(strstr(t_console(), "probe ") == NULL);
}

static void
t274_commands(qboolean add)
{
	if (add)
	{
		Cmd_AddCommand("t_probe", fix160_probe);
		Cmd_AddCommand("t_gamemap", fix160_gamemap);
	}
	else
	{
		Cmd_RemoveCommand("t_probe");
		Cmd_RemoveCommand("t_gamemap");
	}
}

/* The first call is refused, for either reason, and the second would be
   a command by itself. Red before: t_probe runs. Mutant: a refused text
   does not refuse the next one. */
TEST(sv_game_line_in_two_calls_leaves_no_command)
{
	t274_commands(true);
	t274_pieces("t_gamemap \"", "t_probe\n", NULL);
	T_CONSOLE_HAS("with an unmatched quote");
	T_CONSOLE_HAS("the rest of a refused line");
	t274_pieces("t_gamemap a;b", "t_probe\n", NULL);
	T_CONSOLE_HAS("more than one command");
	T_CONSOLE_HAS("the rest of a refused line");
	t274_pieces("t_gamemap \"t_probe", "\"\n", NULL);
	t274_commands(false);
}

/* The same with a level name in a call of its own. Red before: t_probe
   runs. Mutants: the one above; only the first text after the refused one
   is refused (the last row). */
TEST(sv_game_line_in_three_calls_leaves_no_command)
{
	t274_commands(true);
	t274_pieces("t_gamemap \"", "t_probe ", "\"\n");
	t274_pieces("t_gamemap a;b", "t_probe ", "\n");
	t274_pieces("t_gamemap \"", "base2 ", "t_probe\n");
	t274_commands(false);
}

/* After its line end a refused line refuses nothing more: the game's next
   line runs. What was queued of it before the refusal is a line of its
   own and does not take in the line queued next. Mutants: the line end
   does not end the refusal; no line end is queued. */
TEST(sv_game_refused_line_ends_at_its_line_end)
{
	t274_commands(true);
	t274_pieces("t_gamemap \"", "\n", "t_gamemap base2\n");
	T_CONSOLE_HAS("mapname base2\n");
	t274_pieces("t_gamemap \"\n", "t_gamemap base2\n", NULL);
	T_CONSOLE_HAS("mapname base2\n");
	t274_pieces("t_gamemap ", "a;b", "\n");
	t274_pieces("t_gamemap ", "a;b", NULL);
	t274_pieces("t_gamemap ", "\"a\n", NULL);
	t274_commands(false);
}

/* A refused line that is never finished ends with its server frame, as
   the one ExitLevel cuts does. Mutant: the frame is not looked at. */
TEST(sv_game_refused_line_ends_with_its_frame)
{
	t274_commands(true);
	t274_pieces("t_gamemap \"base2", NULL, NULL);
	t274_pieces("t_gamemap base2\n", NULL, NULL);
	T_CONSOLE_HAS("mapname base2\n");
	T_CHECK(strstr(t_console(), "refused") == NULL);
	t274_commands(false);
}

/* A line in several calls, none with an unmatched quote, is one line, as
   before. Mutant: a text without a line end is refused. */
TEST(sv_game_valid_line_in_two_calls_runs)
{
	t274_commands(true);
	t274_pieces("t_gamemap ", "base2\n", NULL);
	T_CONSOLE_HAS("mapname base2\n");
	T_CHECK(strstr(t_console(), "refused") == NULL);
	t274_pieces("t_gamemap ", "\"a;b\"", "\n");
	T_CONSOLE_HAS("mapname a;b\n");
	T_CHECK(strstr(t_console(), "refused") == NULL);
	t274_commands(false);
}

/*
 * FIX446: the output of a remote command goes to its sender until the
 * command ends, also when it ends in an error. Each case is a child whose
 * console, log and replies are read: a fatal error ends it.
 */
#define T446_PW "t_word"
#define T446_FIT (SV_OUTPUTBUF_LENGTH - 1) /* the longest text of one reply */

static void
t446_replies(void)
{
	t_text_t got = {0};

	drain_replies(&got);
	printf("t_replies:\n%s", got.data ? got.data : "");
	t_text_free(&got);
}

static void
t446_error_f(void)
{
	Com_Printf("t_output\n");

	if (!strcmp(Cmd_Argv(2), "unsendable"))
	{
		net_from.type = 99; /* NET_SendPacket: a fatal error */
	}

	Com_Error((int)strtol(Cmd_Argv(1), NULL, 10), "t_error_text");
}

static void
t446_error_child(void *arg)
{
	extern cvar_t *logfile_active;
	t_text_t junk = {0};
	int i;

	drain_replies(&junk);
	t_text_free(&junk);
	atexit(t446_replies);
	logfile_active = Cvar_Get("logfile", "2", 0);
	Cvar_Set("logfile", "2");
	Cvar_Set("rcon_password", T446_PW);
	Cmd_AddCommand("t_error", t446_error_f);

	if (YQ2_SETJMP(abortframe) == 0)
	{
		rcon_sends(va("rcon " T446_PW " t_error %s", (const char *)arg));
	}

	Com_Printf("t_next\n");

	for (i = 0; i < SV_OUTPUTBUF_LENGTH; i++)
	{
		Com_Printf("t_later\n"); /* more than the buffer holds */
	}
}

/* One case, arg being the code of its error (ERR_FATAL 0, ERR_DROP 1,
   ERR_DISCONNECT 2): its replies are returned, its console and log checked. */
static const char *
t446_error(const char *arg, int status, qboolean goes_on)
{
	static char out[65536];
	char log[4096], path[MAX_OSPATH];
	char *replies;
	size_t len;
	FILE *f;

	T_EQ_INT(t_expect_exit(t446_error_child, (void *)arg, out, sizeof(out)), status);
	replies = strstr(out, "t_replies:\n");
	T_REQUIRE(replies != NULL);
	*replies++ = 0;

	Com_sprintf(path, sizeof(path), "%s/qconsole.log", FS_Gamedir());
	f = fopen(path, "r");
	T_REQUIRE(f != NULL);
	len = fread(log, 1, sizeof(log) - 1, f);
	log[len] = 0;
	fclose(f);
	remove(path);

	T_CHECK(strstr(out, "ERROR: t_error_text\n") != NULL);
	T_CHECK(strstr(log, "ERROR: t_error_text\n") != NULL);
	T_CHECK(strstr(out, "t_output") == NULL);
	T_EQ_INT(strstr(out, "\nt_next\n") != NULL, goes_on);
	T_EQ_INT(strstr(log, "\nt_next\n") != NULL, goes_on);
	return replies;
}

/* The sender gets the output, then the error, and nothing after it. */
#define T446_REPLY "_replies:\n  reply: \\xff\\xff\\xff\\xffprint\\nt_output\\n" \
	"********************\\nERROR: t_error_text\\n********************\\n\n"

TEST(sv_rcon_error_ends_the_redirect)
{
	T_EQ_STR(t446_error("1", 0, true), T446_REPLY);
	T_EQ_STR(t446_error("2", 0, true), T446_REPLY);
	T_EQ_STR(t446_error("0", 1, false), T446_REPLY);
}

/* The reply itself ends in an error: the server ends, with the text of the
   first error on its console and in its log. */
TEST(sv_rcon_error_in_the_reply)
{
	T_EQ_STR(t446_error("1 unsendable", 1, false), "_replies:\n");
	T_EQ_STR(t446_error("0 unsendable", 1, false), "_replies:\n");
}

/* A line of a given length behind some other output. */
static char t446_text[5001];

static void
t446_line_f(void)
{
	Com_Printf("%.*s", (int)strtol(Cmd_Argv(1), NULL, 10), t446_text);
	Com_Printf("%.*s", (int)strtol(Cmd_Argv(2), NULL, 10), t446_text);
}

static void
t446_line_child(void *arg)
{
	/* the output before, the line, the replies. The longest line is 4095
	   (MAXPRINTMSG); a longer one is cut there, as on the console. */
	static const int rows[][3] = {
		{ 0, T446_FIT, 1 }, { 8, T446_FIT - 8, 1 }, { 8, T446_FIT - 7, 2 },
		{ 0, T446_FIT + 1, 2 }, { 8, T446_FIT + 1, 3 },
		{ T446_FIT, T446_FIT + 1, 3 }, { 0, 2 * T446_FIT, 2 },
		{ 8, 2 * T446_FIT + 1, 4 }, { 0, 4095, 3 }, { 8, 4095, 4 },
		{ T446_FIT, 4095, 4 }, { 8, 5000, 4 },
	};
	static char want[8192], got[8192];
	static byte packet[MAX_MSGLEN + 1];
	sizebuf_t reply;
	netadr_t from;
	t_text_t junk = {0};
	size_t i;
	int n;

	(void)arg;
	drain_replies(&junk);
	t_text_free(&junk);
	Cvar_Set("rcon_password", T446_PW);
	Cmd_AddCommand("t_line", t446_line_f);

	for (i = 0; i < sizeof(t446_text) - 1; i++)
	{
		t446_text[i] = 'a' + (i / 7 + i) % 26;
	}

	for (i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
	{
		rcon_sends(va("rcon " T446_PW " t_line %i %i", rows[i][0], rows[i][1]));
		got[0] = 0;

		for (n = 0; ; n++)
		{
			memset(packet, 0, sizeof(packet));
			SZ_Init(&reply, packet, MAX_MSGLEN);

			if (!NET_GetPacket(NS_CLIENT, &from, &reply))
			{
				break;
			}

			T_EQ_MEM(packet, "\xff\xff\xff\xffprint\n", 10);
			Q_strlcat(got, (char *)packet + 10, sizeof(got));
		}

		snprintf(want, sizeof(want), "%.*s%.*s", rows[i][0], t446_text,
			rows[i][1] < 4095 ? rows[i][1] : 4095, t446_text);
		T_EQ_INT(n, rows[i][2]);
		T_EQ_STR(got, want);
	}
}

TEST(sv_rcon_line_of_any_length)
{
	static char out[65536];

	T_EQ_INT(t_expect_exit(t446_line_child, NULL, out, sizeof(out)), 0);
}

/* A flush that prints, as NET_SendPacket does when the send fails: that
   line is the console's, and the flush is not started again. */
static char t446_flushed[64];

static void
t446_flush(int target, char *buffer)
{
	(void)target;
	Q_strlcat(t446_flushed, buffer, sizeof(t446_flushed));
	Q_strlcat(t446_flushed, "|", sizeof(t446_flushed));
	Com_Printf("t_send_failed\n");
}

static void
t446_flush_child(void *arg)
{
	char buf[8];

	(void)arg;
	Com_BeginRedirect(RD_PACKET, buf, sizeof(buf), t446_flush);
	Com_Printf("one");
	Com_Printf("three");
	Com_Printf("a long line");
	Com_EndRedirect();
	Com_BeginRedirect(RD_PACKET, buf, 1, t446_flush); /* refused: no room for text */
	Com_Printf("t_next\n");
	T_EQ_STR(t446_flushed, "one|three|a long |line|");
}

TEST(sv_redirect_flush_that_prints)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(t446_flush_child, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "t_send_failed\nt_send_failed\nt_send_failed\n"
		"t_send_failed\nt_next\n") != NULL);
}

/* With no redirect Com_Error prints the text of an ERR_DROP only: a
   disconnect leaves the console as it was. */
static void
t446_plain_child(void *arg)
{
	(void)arg;

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Com_Error(ERR_DISCONNECT, "t_error_text");
	}

	Com_Printf("t_next\n");
}

TEST(sv_error_without_a_redirect)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(t446_plain_child, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "t_next\n") != NULL);
	T_CHECK(strstr(out, "ERROR:") == NULL);
}

/* The suite's own capture is the only other redirect: an error ends it
   too, and it holds the error's text and, after it, the next line. */
TEST(sv_redirect_of_the_suite)
{
	T_EXPECT_DROP(Com_Error(ERR_DROP, "t_error_text"));
	Com_Printf("t_next\n");
	T_CONSOLE_HAS("ERROR: t_error_text\n********************\nt_next\n");
}

/*
 * The accept reply of SVC_DirectConnect (FIX8): "client_connect" and
 * nothing after it, whether or not a download server is configured.
 * Seam: the real SVC_DirectConnect through the loopback, with a fake
 * game module whose ClientConnect accepts.
 */
static qboolean
fix8_accept(edict_t *ent, char *userinfo)
{
	(void)ent;
	(void)userinfo;
	return true;
}

static void
fix8_userinfo(edict_t *ent, char *userinfo)
{
	(void)ent;
	(void)userinfo;
}

static void
fix8_connect_reply(t_text_t *pin)
{
	static edict_t edicts[4];
	static client_t clients[2];
	static game_export_t fake_ge;
	game_export_t *saved_ge = ge;
	client_t *saved_clients = svs.clients;
	client_t *saved_sv_client = sv_client;
	t_text_t junk = {0};

	memset(clients, 0, sizeof(clients));
	memset(&fake_ge, 0, sizeof(fake_ge));
	fake_ge.edicts = edicts;
	fake_ge.edict_size = sizeof(edicts[0]);
	fake_ge.ClientConnect = fix8_accept;
	fake_ge.ClientUserinfoChanged = fix8_userinfo;
	ge = &fake_ge;
	svs.clients = clients;
	Cvar_FullSet("maxclients", "2", CVAR_SERVERINFO | CVAR_LATCH);
	drain_replies(&junk);
	t_text_free(&junk);

	client_sends("connect 34 1 1 \"\\name\\bob\"");
	T_EQ_INT(drain_replies(pin), 1);

	ge = saved_ge;
	svs.clients = saved_clients;
	sv_client = saved_sv_client;
	Cvar_FullSet("maxclients", "1", CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_Set("sv_downloadserver", "");
}

TEST(sv_connect_reply_has_no_dlserver)
{
	t_text_t pin = {0};

	fix8_connect_reply(&pin);
	T_CHECK(pin.data && strcmp(pin.data, "  reply: \\xff\\xff\\xff\\xffclient_connect\n") == 0);
	t_text_free(&pin);

	/* A leftover "sv_downloadserver" cvar changes nothing. */
	Cvar_Set("sv_downloadserver", "http://example.invalid/q2");
	fix8_connect_reply(&pin);
	T_CHECK(pin.data && strcmp(pin.data, "  reply: \\xff\\xff\\xff\\xffclient_connect\n") == 0);
	t_text_free(&pin);
}
