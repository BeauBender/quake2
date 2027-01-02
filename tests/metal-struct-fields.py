"""The reader behind tests/check-metal-struct-fields.sh (FIX582): compares the
fields of each struct that a Metal shader reads from a buffer with those of the
struct the host fills it from. Run as: python3 -I metal-struct-fields.py ROOT
ROWS. One line for each fault, then "= <structs> <listed>"; exit 2 when the
source cannot be read. The rules are in the header of the check."""
import bisect
import os
import re
import sys

KINDS = {'float': 'f4', 'int': 'i4', 'uint': 'u4', 'unsigned': 'u4', 'half': 'f2', 'short': 'i2', 'ushort': 'u2',
	'char': 'i1', 'uchar': 'u1', 'bool': 'b1', 'double': 'f8', 'long': 'i8', 'ulong': 'u8', 'atomic_uint': 'u4',
	'atomic_int': 'i4', 'int8_t': 'i1', 'uint8_t': 'u1', 'int16_t': 'i2', 'uint16_t': 'u2', 'int32_t': 'i4',
	'uint32_t': 'u4', 'int64_t': 'i8', 'uint64_t': 'u8', 'size_t': 'u8', 'byte': 'u1', 'qboolean': 'i4'}
WORDS = {'unsigned int': 'uint', 'signed int': 'int', 'unsigned short': 'ushort', 'unsigned char': 'uchar',
	'unsigned long': 'ulong', 'signed char': 'char'}
VECTOR = re.compile(r'^(packed_)?(float|half|int|uint|short|ushort|char|uchar)([234])(?:x([234]))?$')
PAD = re.compile(r'^_*pad\d*$')
NAME = r'[A-Za-z_]\w*'


class Unread(Exception):
	pass


def strip_comments(s):
	def blank(m):
		t = m.group(0)
		return t if t[0] in '"\'' else re.sub(r'[^\n]', ' ', t)
	return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', blank, s, flags=re.S)


def preprocess(s, metal):
	"""The lines one of the two compilers reads: __METAL_VERSION__ and #if 0 are decided, any other #if keeps both halves."""
	out, stack = [], []
	for line in s.split('\n'):
		t = re.sub(r'\s+', ' ', line.strip())
		t = re.sub(r'^# ', '#', t)
		if t.startswith('#if'):
			known = None
			if t in ('#ifdef __METAL_VERSION__', '#if defined(__METAL_VERSION__)', '#if defined __METAL_VERSION__'):
				known = metal
			elif t in ('#ifndef __METAL_VERSION__', '#if !defined(__METAL_VERSION__)', '#if !defined __METAL_VERSION__'):
				known = not metal
			elif t == '#if 0':
				known = False
			stack.append([known, True if known is None else known])
			line = ''
		elif t.startswith('#el') and stack:
			known, on = stack[-1]
			stack[-1][1] = True if known is None else ((not known) if t.startswith('#else') else not on)
			line = ''
		elif t.startswith('#endif') and stack:
			stack.pop()
			line = ''
		out.append(line if all(on for _, on in stack) else '')
	return '\n'.join(out)


class Struct:
	def __init__(self, path, line, names, body):
		self.path, self.line, self.names, self.body = path, line, names, body


class Source:
	"""One file as one of the two compilers reads it."""

	def __init__(self, root, path, metal):
		with open(os.path.join(root, path), encoding='utf-8') as f:
			raw = f.read()
		self.path, self.metal = path, metal
		self.text = preprocess(strip_comments(raw), metal)
		self.starts = [m.start() for m in re.finditer('\n', self.text)]
		self.structs = []
		self.includes = [os.path.normpath(os.path.join(os.path.dirname(path), i))
			for i in re.findall(r'^[ \t]*#[ \t]*(?:include|import)[ \t]*"([^"]*)"', self.text, re.M)]
		self.macros = dict(re.findall(r'^[ \t]*#[ \t]*define[ \t]+(' + NAME + r')[ \t]+(.+?)[ \t]*$', self.text, re.M))
		for body in re.findall(r'\benum\b[^{};()]*\{([^}]*)\}', self.text):
			value = '-1'
			for e in body.split(','):
				m = re.match(r'\s*(' + NAME + r')\s*(?:=(.*))?$', e.strip(), re.S)
				if m:
					value = m.group(2).strip() if m.group(2) else '(%s)+1' % value
					self.macros.setdefault(m.group(1), value)
		for m in re.finditer(r'\bstruct\b([^;{}()=]*(?:\([^;{}]*\)[^;{}()=]*)?)\{', self.text):
			end = self.close(m.end() - 1)
			if end < 0:
				raise Unread('%s:%d: a struct with no end' % (path, self.line(m.start())))
			head = re.sub(r'(alignas|__attribute__)\s*\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\)', ' ', m.group(1))
			names = re.findall(NAME, head)[:1]
			named = names or re.search(r'\btypedef\s*$', self.text[max(0, m.start() - 40):m.start()])
			tail = re.match(r'[^;={]*', self.text[end + 1:]).group(0)
			tail = re.sub(r'\[[^\]]*\]', ' ', tail)
			if re.match(r'^[\s*,\w]*$', tail):
				# a struct with no name is known by its file and its variable
				names += [n if named else '%s:%s' % (os.path.basename(path), n) for n in re.findall(NAME, tail)]
			self.structs.append(Struct(path, self.line(m.start()), names, self.text[m.end():end]))

	def line(self, at):
		return bisect.bisect_left(self.starts, at) + 1

	def close(self, at):
		depth = 0
		for m in re.compile('[{}]').finditer(self.text, at):
			depth += 1 if m.group(0) == '{' else -1
			if depth == 0:
				return m.start()
		return -1


class Side:
	"""The structs and constants one side sees."""

	def __init__(self, sources):
		self.sources = sources
		self.by_name, self.macros, self.typedefs = {}, {}, {}
		for s in sources:
			for d in s.structs:
				for n in d.names:
					self.by_name.setdefault(n, []).append(d)
			for k, v in s.macros.items():
				self.macros.setdefault(k, v)
			for t, n, dim in re.findall(r'\btypedef\s+([\w \t]+?)[ \t]+(' + NAME + r')[ \t]*((?:\[[^\]]*\])*)[ \t]*;', s.text):
				self.typedefs.setdefault(n, (t, dim))
		for n, (t, dim) in self.typedefs.items():
			for d in self.by_name.get(t.split()[-1], []) if not dim else []:
				self.by_name.setdefault(n, []).append(d)
				d.names.append(n)
		self.metal = sources[0].metal if sources else False

	def number(self, expr, depth=0):
		if depth > 20:
			raise Unread('the array size "%s" has no end' % expr)

		def sub(m):
			if m.group(0) not in self.macros:
				raise Unread('the array size "%s" has the unknown name %s' % (expr, m.group(0)))
			return '(%d)' % self.number(self.macros[m.group(0)], depth + 1)
		e = re.sub(r'\b(\d+|0[xX][0-9a-fA-F]+)[uUlL]+\b', r'\1', expr)
		e = re.sub(r'(?<![\w])' + NAME, sub, e).replace('/', '//')
		if not re.match(r'^[\d\sxXa-fA-F+*/()<>-]+$', e):
			raise Unread('the array size "%s" is no number' % expr)
		try:
			return int(eval(e, {'__builtins__': {}}))
		except Exception:
			raise Unread('the array size "%s" is no number' % expr)

	def type(self, t, near, depth=0):
		"""(size, alignment, [(path, kind, [offset])]) of a type; near: the file whose own struct of that name comes first."""
		t = ' '.join(w for w in t.split() if w not in ('const', 'volatile', 'struct'))
		t = WORDS.get(t, t)
		if depth > 8:
			raise Unread('the type %s has no end' % t)
		if t in KINDS:
			n = int(KINDS[t][1:])
			return n, n, [('', KINDS[t], [0])]
		m = VECTOR.match(t) if self.metal else None
		if m:
			n = int(KINDS[m.group(2)][1:])
			cols, rows = (int(m.group(3)), int(m.group(4))) if m.group(4) else (1, int(m.group(3)))
			wide = n * rows if m.group(1) else n * (4 if rows == 3 else rows)
			at = [c * wide + r * n for c in range(cols) for r in range(rows)]
			return cols * wide, n if m.group(1) else wide, [('', KINDS[m.group(2)], at)]
		if t in self.by_name:
			d = self.by_name[t]
			return self.layout(next((x for x in d if x.path == near), d[0]), depth + 1)
		if t in self.typedefs:
			base, dim = self.typedefs[t]
			return self.array(self.type(base, near, depth + 1), re.findall(r'\[([^\]]*)\]', dim))
		raise Unread('the type %s is not known' % (t or '?'))

	def array(self, one, dims):
		size, align, leaves = one
		for d in reversed(dims):
			n = self.number(d)
			if n < 1 or n > 65536:
				raise Unread('the array size "%s" is %d' % (d, n))
			if len(leaves) == 1 and leaves[0][0] == '':
				leaves = [('', leaves[0][1], [k * size + o for k in range(n) for o in leaves[0][2]])]
			else:
				leaves = [('[%d]%s' % (k, p), kind, [k * size + o for o in at]) for k in range(n) for p, kind, at in leaves]
			size *= n
		return size, align, leaves

	def fields(self, d):
		"""(type, name, [dimension]) of each field of a struct, in order."""
		body = re.sub(r'\[\[.*?\]\]', ' ', d.body, flags=re.S)
		if re.search(r'^[ \t]*#', body, re.M):
			raise Unread('a line of the preprocessor stands inside it')
		if '{' in body or ':' in body or '(' in body:
			raise Unread('it holds more than plain fields')
		out = []
		for decl in body.split(';'):
			decl = ' '.join(decl.split())
			if not decl:
				continue
			m = re.match(r'^((?:' + NAME + r' )+)(' + NAME + r'.*)$', decl)
			if not m:
				raise Unread('the field "%s" is no plain field' % decl)
			for one in m.group(2).split(','):
				f = re.match(r'^ ?(' + NAME + r') ?((?:\[[^\]]*\] ?)*)$', one)
				if not f:
					raise Unread('the field "%s" is no plain field' % decl)
				out.append((m.group(1).strip(), f.group(1), re.findall(r'\[([^\]]*)\]', f.group(2))))
		if not out:
			raise Unread('it has no field')
		return out

	def layout(self, d, depth=0):
		at, most, leaves = 0, 1, []
		for t, name, dims in self.fields(d):
			size, align, inner = self.array(self.type(t, d.path, depth), dims)
			at = (at + align - 1) // align * align
			most = max(most, align)
			for p, kind, offs in inner:
				leaves.append((name + ('' if p == '' or p[0] == '[' else '.') + p, kind, [at + o for o in offs]))
			at += size
		return (at + most - 1) // most * most, most, leaves


def spell(leaf):
	what = {'f': 'float', 'i': 'int', 'u': 'uint', 'b': 'bool'}[leaf[1][0]]
	bits = '' if leaf[1] in ('f4', 'i4', 'u4', 'b1') else str(8 * int(leaf[1][1:]))
	return '%s%s%s %s at byte %d' % (what, bits, '' if len(leaf[2]) == 1 else ' x %d' % len(leaf[2]), leaf[0], leaf[2][0])


def pads_out(leaves):
	return [x for x in leaves if not PAD.match(re.split(r'[.\[]', x[0])[-1] or x[0])]


def main():
	root, rows_path = sys.argv[1], sys.argv[2]
	faults = []
	pairs, splits, listed, hostonly = {}, {}, {}, {}
	with open(rows_path, encoding='utf-8') as f:
		for row in f:
			w = row.split()
			if not w or w[0].startswith('#'):
				continue
			if w[0] == 'pair' and len(w) > 4 and w[4] in ('whole', 'prefix'):
				pairs[w[1], w[2]] = (w[3], w[4])
			elif w[0] == 'split' and len(w) > 4:
				splits[w[1], w[2]] = w[3:]
			elif w[0] == 'numbers' and row.count('|') == 2:
				listed[w[1]] = ' '.join(row.split('|')[1].split())
			elif w[0] == 'host' and len(w) > 2:
				hostonly[w[1]] = 1
			else:
				faults.append('the row "%s" has no known form' % row.strip())
	used = set()

	dirs = {}
	for d, subs, names in os.walk(os.path.join(root, 'src')):
		subs.sort()
		if any(n.endswith('.metal') for n in names):
			rel = os.path.relpath(d, root)
			if not any(rel.startswith(x + os.sep) for x in dirs):
				dirs[rel] = 1
	if not dirs:
		raise Unread('src: no shader found')

	ncompared, nlisted = 0, 0
	for base in sorted(dirs):
		paths = sorted(os.path.relpath(os.path.join(d, n), root) for d, _, names in os.walk(os.path.join(root, base)) for n in names)
		shaders = [Source(root, p, True) for p in paths if p.endswith(('.metal', '.h'))]
		host = Side([Source(root, p, False) for p in paths if p.endswith(('.h', '.m', '.c'))])
		by_path = {s.path: s for s in shaders}
		matched, ours = set(), 0

		for s in (x for x in shaders if x.path.endswith('.metal')):
			reach, queue = [], [s.path]
			while queue:
				p = queue.pop(0)
				if p in by_path and by_path[p] not in reach:
					reach.append(by_path[p])
					queue += by_path[p].includes
			side = Side(reach)
			short = os.path.basename(s.path)
			bound = {}
			# a pointer or a reference into the memory the host fills
			for m in re.finditer(r'\b(?:device|constant)\s+(?:const\s+|volatile\s+|struct\s+)*(' + NAME + r')\s*(?:const\s*)?[*&]', s.text):
				bound.setdefault(m.group(1), s.line(m.start()))
			for m in re.finditer(r'\[\[\s*buffer\s*\(', s.text):
				decl = re.split(r'[,(;]', s.text[:m.start()])[-1]
				if re.search(r'\b(?:device|constant)\b[\s\w]*[*&]\s*(?:const\s+)?' + NAME + r'\s*$', decl) or re.search(r'\b(instance|primitive)_acceleration_structure\b', decl):
					continue
				t = re.match(r'^\s*(?:(?:device|constant|const)\s+)+(' + NAME + r')\s+' + NAME + r'\s*\[[^\]]*\]\s*$', decl)
				if t:
					bound.setdefault(t.group(1), s.line(m.start()))
				else:
					faults.append('%s:%d: the buffer argument "%s" is of no form this check reads: write it as "constant X &name" or "device X *name"'
						% (s.path, s.line(m.start()), ' '.join(decl.split())))
			# and each struct of the file that a host struct shares its name with
			for d in s.structs:
				for n in d.names:
					if any(c in host.by_name for c in partners(n)):
						bound.setdefault(n, d.line)

			for name in sorted(bound):
				if name not in side.by_name:
					if name not in KINDS and not VECTOR.match(name) and name not in side.typedefs:
						faults.append('%s:%d: the type %s, which a buffer holds, is defined in no file this check reads' % (s.path, bound[name], name))
					continue
				for d in side.by_name[name]:
					# a struct of an included file is compared where that file is, unless no shader is
					if d.path != s.path and d.path.endswith('.metal'):
						continue
					what = '%s:%d: struct %s' % (d.path, d.line, name)
					row = (short, name) if (short, name) in pairs else ('*', name)
					part = 'whole'
					if row in pairs:
						used.add(('pair',) + row)
						names, part = [pairs[row][0]], pairs[row][1]
					elif name in listed:
						names = []
					else:
						names = partners(name)
					them = [h for n in names for h in host.by_name.get(n, [])]
					# a header that both compilers read: its one struct is the partner when the host's code names it and has no other
					if row not in pairs:
						them = [h for h in them if h.path != d.path] or [h for h in them if any(named(x, h.names) for x in host.sources)]
					if name in listed and row not in pairs:
						used.add(('numbers', name))
						unread = False
						try:
							have = '; '.join('%s %s%s' % (t, n, ''.join('[%s]' % x for x in dims)) for t, n, dims in side.fields(d))
						except Unread as e:
							unread, have = True, str(e)
						if listed[name] != ('-' if unread else have):
							faults.append('%s: its fields are "%s", and the host, which fills them as plain numbers, goes by "%s": '
								'put them back, or change the host\'s numbers and the row in tests/metal-struct-fields.txt with them' % (what, have, listed[name]))
						ours += 1
						nlisted += name not in matched
						matched.add(name)
						continue
					if not them:
						faults.append('%s: a shader reads it from a buffer and no host struct is its partner: name the host\'s struct %s_t, '
							'or give it a row in tests/metal-struct-fields.txt (a pair with another name, or numbers with the reason)' % (what, name))
						continue
					for h in them:
						hname = next(n for n in names if n in h.names)
						if (d.path, d.line, h.path, h.line) in matched:
							continue
						matched.update([(d.path, d.line, h.path, h.line), hname] + h.names)
						ncompared += 1
						ours += 1
						fault = compare(side, d, host, h, part, splits, name, used)
						if fault:
							faults.append('%s and %s:%d: %s differ: %s' % (what, h.path, h.line, hname, fault))
		if not ours:
			faults.append('%s: a directory with a shader and no struct that the host fills' % base)

		# the other way round: a struct that a back end hands over, and no shader's struct is its partner
		for s in (x for x in host.sources if x.path.endswith('.m')):
			for name, line in sorted(handed(s, host).items()):
				if name in matched:
					continue
				if name in hostonly:
					used.add(('host', name))
					nlisted += 1
					continue
				faults.append('%s:%d: %s goes to the GPU by its bytes and no shader\'s struct is its partner: name the shader\'s struct %s, '
					'or give it a row in tests/metal-struct-fields.txt (pair, or host with the reason)' % (s.path, line, name, re.sub('_t$', '', name)))

	for kind, table in (('pair', pairs), ('split', splits), ('numbers', listed), ('host', hostonly)):
		for k in table:
			k = k if isinstance(k, tuple) else (k,)
			if (kind,) + k not in used:
				faults.append('tests/metal-struct-fields.txt: the row "%s %s" matches nothing: take it out' % (kind, ' '.join(k)))
	for f in dict.fromkeys(faults):
		print(f)
	print('= %d %d' % (ncompared, nlisted))


def named(s, names):
	return not s.path.endswith('.h') and any(re.search(r'\b' + n + r'\b', s.text) for n in names)


def partners(name):
	other = re.sub('^rm_', 'rmb_', name)
	out = [name + '_t', name]
	return out + ([other + '_t', other] if other != name else [])


def handed(s, host):
	"""The host structs whose bytes a back end's file hands to the GPU: the type of a sizeof, or of the variable in a statement that gives bytes."""
	out = {}
	for m in re.finditer(r'\bsizeof\s*\(\s*(?:struct\s+)?(' + NAME + r')\s*\)', s.text):
		if m.group(1) in host.by_name:
			out.setdefault(m.group(1), s.line(m.start()))
	for m in re.finditer(r'(?<=[;{}])[^;{}]*(?=[;{}])', s.text):
		if not re.search(r'Bytes:|ring_take\s*\(|ring2\s*\(|ring_alloc\s*\(', m.group(0)):
			continue
		for v in re.finditer(r'(?:Bytes:\s*|\bsizeof\s*\()\s*[&*]?\s*([\w.>\[\]-]+)', m.group(0)):
			var = re.split(r'\.|->', re.sub(r'\[[^\]]*\]', '', v.group(1)))[-1]
			if not re.match(NAME + '$', var):
				continue
			at = m.start() + v.start()
			kind = None
			for t in re.finditer(r'\b(' + NAME + r')[\s*]+(?:const\s+)?' + var + r'\b\s*[;,=)\[]', s.text[:at]):
				if t.group(1) in host.by_name:
					kind = (t.start(), t.group(1))
				elif t.group(1) in KINDS:
					kind = None
			for d in s.structs:
				if '%s:%s' % (os.path.basename(s.path), var) in d.names and d.line <= s.line(at) and (not kind or s.line(kind[0]) < d.line):
					kind = (0, d.names[0])
			if kind:
				out.setdefault(kind[1], s.line(at))
	return out


def compare(side, d, host, h, part, splits, name, used):
	try:
		size, _, a = side.layout(d)
	except Unread as e:
		return 'the shader\'s cannot be read: %s' % e
	try:
		hsize, _, b = host.layout(h)
	except Unread as e:
		return 'the host\'s cannot be read: %s' % e
	a, b = pads_out(a), pads_out(b)
	# a host's array that the shader has as one field a number, in the order of the row
	wide = []
	for leaf in b:
		words = splits.get((name, leaf[0]))
		if words:
			used.add(('split', name, leaf[0]))
			if len(words) != len(leaf[2]):
				return '%s has %d numbers and its row in tests/metal-struct-fields.txt %d names' % (leaf[0], len(leaf[2]), len(words))
			wide += [(w, leaf[1], [o]) for w, o in zip(words, leaf[2])]
		else:
			wide.append(leaf)
	b = wide
	for k in range(max(len(a), len(b))):
		if k >= len(a):
			if part == 'prefix':
				break
			return 'the host has %s and the shader has no such field' % spell(b[k])
		if k >= len(b):
			return 'the shader has %s and the host has no such field' % spell(a[k])
		if a[k] != b[k]:
			more = ''
			if a[k][0].startswith(b[k][0] + '_'):
				more = ' (an array that the shader has in parts needs a "split %s %s" row in tests/metal-struct-fields.txt)' % (name, b[k][0])
			return 'the shader has %s where the host has %s%s' % (spell(a[k]), spell(b[k]), more)
	if part == 'whole' and size != hsize:
		return 'the shader\'s is %d bytes and the host\'s %d' % (size, hsize)
	return ''


try:
	main()
except (Unread, OSError, UnicodeDecodeError) as e:
	print('cannot read the source: %s' % e)
	sys.exit(2)
