# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import fnmatch
from pathlib import Path

import fail
import rewrite
import unprobed
from shared import die, part_of

DECIDED = {'IfStmt': 0, 'WhileStmt': 0, 'DoStmt': 1, 'ConditionalOperator': 0, 'ForStmt': 2}
LOGICAL = ('&&', '||')
UNMEASURED = ('ConstantExpr', 'UnaryExprOrTypeTraitExpr', 'GenericSelectionExpr', 'StaticAssertDecl', 'EnumDecl')
WRAPPERS = ('ParenExpr', 'ImplicitCastExpr')
SAID = {'function': ['no case calls this function'], 'case': ['no case reaches this case'],
        'condition': ['no case makes this condition false', 'no case makes this condition true']}
TOP = r'''#ifdef __wasm__
[[gnu::section("c23b"), gnu::used]] static struct {
    unsigned bits;
    unsigned start;
    _Atomic unsigned char hits[%(bits)d];
} %(p)schunk = { %(bits)du, %(start)du, {} };
static _Atomic unsigned char *%(p)sat = %(p)schunk.hits;
#else
static _Atomic unsigned char %(p)shits[%(bits)d];
static _Atomic unsigned char *%(p)sat = %(p)shits;
#endif
[[maybe_unused]] static bool %(p)s(bool c, unsigned id)
{
    unsigned %(p)sk = 2u * id + (c ? 1u : 0u);

    if (!%(p)sat[%(p)sk])
        %(p)sat[%(p)sk] = 1;
    return (c);
}
[[maybe_unused]] static void %(p)shit_(unsigned id)
{
    if (!%(p)sat[2u * id + 1u])
        %(p)sat[2u * id + 1u] = 1;
}
'''
MAP = r'''#ifndef __wasm__
#include "%(runtime)s/outcomes.h"
[[gnu::constructor]] static void %(p)smap(void)
{
    _Atomic unsigned char *%(p)sall = c23_outcomes_keep((const unsigned char *)%(p)shits, %(start)du, %(bits)du);

    if (%(p)sall)
        %(p)sat = %(p)sall;
}
#endif
'''


def placed(loc, end, root):
    if not loc:
        return None, None
    if rewrite.is_macro(loc):
        loc = loc['expansionLoc']
        if loc.get('isMacroArgExpansion') or 'offset' not in loc:
            return 'macro', rewrite.project_path(loc, root)
    if 'offset' not in loc:
        return None, None
    return loc['offset'] + (loc.get('tokLen', 0) if end else 0), rewrite.project_path(loc, root)


def stripped(node):
    while node.get('kind') in WRAPPERS or (node.get('kind') == 'UnaryOperator' and node.get('opcode') == '!'):
        inner = [child for child in node.get('inner', []) if isinstance(child, dict) and child]
        if not inner:
            return node
        node = inner[0]
    return node


def is_logical(node):
    node = stripped(node)
    return node.get('kind') == 'BinaryOperator' and node.get('opcode') in LOGICAL


def child(raw, index):
    one = raw[index] if len(raw) > index else None
    return one if isinstance(one, dict) and one else None


def traced(top):
    parents, calls, stack = {}, {}, [(top, None)]
    while stack:
        node, parent = stack.pop()
        parents[node.get('id')] = parent
        for side in ('begin', 'end'):
            loc = node.get('range', {}).get(side)
            if rewrite.is_macro(loc):
                call = (loc['expansionLoc'].get('_file'), loc['expansionLoc'].get('offset'))
                token = (loc.get('spellingLoc', {}).get('_file'), loc.get('spellingLoc', {}).get('offset'))
                calls.setdefault(call, {}).setdefault(node.get('id'), set()).add(token)
        stack.extend((one, node.get('id')) for one in node.get('inner', []) if isinstance(one, dict) and one)
    return parents, calls


class Probing:
    def __init__(self, root):
        self.root = root
        self.edits = {}
        self.skips = {}
        self.texts = {}
        self.parents = {}
        self.calls = {}

    def add(self, path, key, edit):
        self.edits.setdefault(path, {})[key] = edit

    def skip(self, loc, kind):
        at, path = placed(loc, False, self.root)
        loc = loc.get('expansionLoc', loc) if isinstance(loc, dict) else {}
        at = loc.get('offset') if not isinstance(at, int) else at
        if path and isinstance(at, int):
            self.skips.setdefault(path, {})[at] = kind

    def walk(self, node, inside=False, depth=0):
        kind = node.get('kind')
        if kind in UNMEASURED or (kind == 'VarDecl' and (node.get('storageClass') == 'static' or node.get('constexpr'))):
            return
        raw = node.get('inner', [])
        if kind == 'FunctionDecl':
            return self.function(node, raw, depth)
        joining = kind == 'BinaryOperator' and node.get('opcode') in LOGICAL
        if inside and kind in DECIDED:
            self.condition(child(raw, DECIDED[kind]), depth)
        elif inside and joining:
            for operand in raw[:2]:
                self.condition(operand, depth + 1)
        elif inside and kind in ('CaseStmt', 'DefaultStmt'):
            self.label(node, raw)
        for one in raw:
            if isinstance(one, dict) and one:
                self.walk(one, inside, depth + 1)

    def function(self, node, raw, depth):
        body = next((one for one in raw if isinstance(one, dict) and one.get('kind') == 'CompoundStmt'), None)
        begin = body.get('range', {}).get('begin') if body else None
        at, path = placed(begin, False, self.root)
        if at == 'macro':
            self.skip(begin, 'function')
        if not isinstance(at, int) or not path:
            return
        named = placed(node.get('loc'), False, self.root)[0]
        self.add(path, ('function', at), ('function', at + 1, named if isinstance(named, int) else at))
        self.parents, self.calls = traced(body)
        self.walk(body, True, depth + 1)

    def label(self, node, raw):
        shown, path = placed(node.get('range', {}).get('begin'), False, self.root)
        if node['kind'] == 'CaseStmt':
            first = child(raw, 0) or {}
            at, path = placed(first.get('range', {}).get('end'), True, self.root)
        else:
            at = shown + len('default') if isinstance(shown, int) else shown
        if 'macro' in (at, shown):
            self.skip(node.get('range', {}).get('begin'), 'case')
        elif isinstance(at, int) and isinstance(shown, int) and path:
            self.add(path, ('case', at), ('case', at, shown))

    def condition(self, node, depth):
        if not isinstance(node, dict) or not node or is_logical(node):
            return
        ends = node.get('range', {})
        begin, path = self.edge(ends.get('begin'), False)
        end, last = self.edge(ends.get('end'), True)
        if 'macro' in (begin, end) or self.partial(node):
            return self.skip(ends.get('begin') if rewrite.is_macro(ends.get('begin')) else ends.get('end'), 'condition')
        if not isinstance(begin, int) or not isinstance(end, int) or not path or path != last:
            return
        end = self.called(path, end) if rewrite.is_macro(ends.get('end')) else end
        self.add(path, ('condition', begin, end), ('condition', begin, end, depth))

    def edge(self, loc, end):
        at, path = placed(loc, end, self.root)
        if at == 'macro' and 'offset' in loc['expansionLoc']:
            return placed(loc['expansionLoc'], end, self.root)
        return at, path

    def partial(self, node):
        inner, held = traced(node)
        mine = {call: set().union(*found.values()) for call, found in held.items()}
        above, at = set(), self.parents.get(node.get('id'))
        while at:
            above.add(at)
            at = self.parents.get(at)
        return any(one not in inner and (one not in above or not seen <= mine[call])
                   for call in mine for one, seen in self.calls[call].items())

    def called(self, path, at):
        text = self.texts.setdefault(path, (self.root / path).read_bytes())
        start = at
        while text[at:at + 1] in (b' ', b'\t'):
            at += 1
        if text[at:at + 1] != b'(':
            return start
        level = 0
        while at < len(text):
            level += {b'(': 1, b')': -1}.get(text[at:at + 1], 0)
            at += 1
            if not level:
                return at
        return start


def walked(root, path, found):
    probing = Probing(root)
    probing.walk(found)
    return probing


def rewritten(text, path, edits, prefix, part, outer=(0, '', '')):
    rows, pieces = [], [((outer[0], -1, 0), outer[1])]
    for edit in sorted(edits.values(), key=lambda one: (one[1], one[0])):
        number = len(rows)
        if edit[0] == 'condition':
            _, begin, end, depth = edit
            rows.append(('condition', begin))
            pieces += [((begin, 1, depth), prefix + '(('), ((end, 0, -depth), '), %d)' % number)]
            continue
        kind, at, shown = edit
        at = text.index(b':', at) + 1 if kind == 'case' else at
        rows.append((kind, shown))
        pieces.append(((at, 2, 0), ' %shit_(%d);' % (prefix, number)))
    out, last = bytearray(), 0
    for (at, _, _), piece in sorted(pieces, key=lambda one: one[0]):
        out += text[last:at] + piece.encode()
        last = at
    out += text[last:]
    values = {'p': prefix, 'start': part[0], 'bits': part[1], 'runtime': rewrite.RUNTIME}
    if path.endswith('.h'):
        guard = prefix.upper() + 'GUARD'
        block = '#ifndef %s\n    #define %s\n%s%s#endif\n#line 1\n' % (guard, guard, TOP % values, MAP % values)
        out = block.encode() + bytes(out)
    else:
        out = (TOP % values + '#line 1\n').encode() + bytes(out) + b'\n' + (outer[2] + MAP % values).encode()
    return out, [dict(zip(('kind', 'line', 'col'), (kind,) + rewrite.placing(text, at))) for kind, at in rows]


def mine(config, path, named, claimed=None):
    top, _, inner = path.partition('/')
    if claimed and not claimed(path):
        return False
    return not named or (top in ('src', 'include') and part_of(config, inner) in named)


def gathered(found, probings, only=None):
    for probing in probings:
        for name, tables in found.items():
            for path, table in getattr(probing, name).items():
                if only is None or path in only:
                    tables.setdefault(path, type(table)()).update(table)


def headers_probed(config, values, found):
    root = Path(values['root'])
    missing = unprobed.conditioned(root).difference(*found.values())
    headers = {path for path in missing if path.endswith('.h')}
    if headers:
        gathered(found, [probing for probing, _ in rewrite.each(
            config, values, lambda top, path, tree: walked(top, path, tree), tests=rewrite.EVERY,
            picked=unprobed.tests_reading(root, headers))], headers)
    return unprobed.rows_of(config, values, missing.difference(*found.values()))


def probed(config, values, named=(), claimed=None):
    calls, root = fail.listed(config, values), Path(values['root'])
    edits, skips, outers = {}, {}, {}
    trees = rewrite.each(config, values, lambda top, path, tree: (walked(top, path, tree),
                                                                  rewrite.found(top, path, tree, calls)))
    for (probing, _), _ in trees:
        for path, table in probing.edits.items():
            edits.setdefault(path, {}).update(table)
        for path, table in probing.skips.items():
            skips.setdefault(path, {}).update(table)
    missing = headers_probed(config, values, {'edits': edits, 'skips': skips})
    for (name, used, declared, _), parts in rewrite.united([(found, parts) for (_, found), parts in trees]):
        outers[name] = fail.layer((root / name).read_bytes(), used, declared, calls, parts, Path(name).as_posix())
    edits = {path: table for path, table in edits.items() if mine(config, path, named, claimed)}
    skips = {path: table for path, table in skips.items() if mine(config, path, named, claimed)}
    missing = {path: rows for path, rows in missing.items() if mine(config, path, named, claimed)}
    probes, gaps = written(root, rewrite.new_tree(values, 'branches'), edits, skips, outers)
    return probes, {**gaps, **missing}


def written(root, where, edits, skips, outers):
    rewrite.copy_area(root, where)
    headers = sorted(path for path in edits if path.endswith('.h'))
    probes, (found, _) = {}, parts(edits)
    for path in sorted(edits):
        prefix = 'c23b_h%d_' % headers.index(path) if path in headers else 'c23b_'
        outer = outers.get(path, (0, '', ''))
        out, probes[path] = rewritten((root / path).read_bytes(), path, edits[path], prefix, found[path], outer)
        (where / path).write_bytes(out)
    for path, outer in outers.items():
        if path not in edits and outer[2]:
            (where / path).write_bytes(fail.wrapped((root / path).read_bytes(), outer))
    gaps = {path: [dict(zip(('kind', 'line', 'col'), (kind,) + rewrite.placing((root / path).read_bytes(), at)))
                   for at, kind in sorted(table.items())] for path, table in skips.items()}
    return probes, gaps


def parts(rows):
    found, size = {}, 0
    for path in sorted(rows):
        found[path] = (size, 2 * max(1, len(rows[path])))
        size += found[path][1]
    return found, size


def joined(probes, hits):
    data, (found, _) = hits.read_bytes(), parts(probes)
    return {name: ''.join('1' if one else '0' for one in data[start:start + bits])
            for name, (start, bits) in found.items()}


BRANCH_SIDE = {'true': 'no case makes this condition true',
               'false': 'no case makes this condition false',
               'function': 'no case calls this function',
               'case': 'no case reaches this case'}
MACRO = 'is in a macro, and is not measured'


def sided(side, said):
    return BRANCH_SIDE.get(side) == said or (side == 'macro' and said.endswith(MACRO)) \
        or (side == 'file' and said == unprobed.SAYS)


def excused(listed, system, name, line, col, said):
    for entry in listed:
        whole = entry.get('side') == 'file' and 'line' not in entry and 'col' not in entry
        if (entry.get('why') and (whole or (entry.get('line') == line and entry.get('col') == col))
                and sided(entry.get('side'), said) and fnmatch.fnmatch(name, entry['path'])
                and (not entry.get('system') or entry['system'] == system)):
            entry['hits'] = entry.get('hits', 0) + 1
            return True
    return False


def reported(probes, gaps, hits, excepted=(), system=None, named=()):
    if named:
        print('branches: measured parts %s' % ', '.join(named))
    unprobed.tell(gaps)
    seen, outcomes, every = joined(probes, hits), [], []
    for name, rows in probes.items():
        bits = seen[name]
        for number, row in enumerate(rows):
            sides = SAID[row['kind']]
            for side, said in zip(range(2 - len(sides), 2), sides):
                every.append((name, row['line'], row['col'], said))
                if bits[2 * number + side] == '0':
                    outcomes.append((name, row['line'], row['col'], said))
    total = len(every)
    gapped = [(name, row['line'], row['col'], unprobed.SAYS if row['kind'] == unprobed.UNPROBED
               else 'this %s %s' % (row['kind'], MACRO))
              for name, rows in gaps.items() for row in rows if row['kind'] != unprobed.ELSEWHERE]
    listed = [dict(entry) for entry in excepted]
    missed = [fault for fault in outcomes if not excused(listed, system, *fault)]
    macros = [fault for fault in gapped if not excused(listed, system, *fault)]
    exempt = len(outcomes) - len(missed) + len(gapped) - len(macros)
    stale = []
    for entry in listed:
        if entry.get('system') and entry['system'] != system:
            continue
        where = (entry.get('path', '?'), entry.get('line', 0), entry.get('col', 0))
        reach = entry.get('may_reach', False)
        if not isinstance(reach, bool):
            stale.append(where + ('may_reach is true or false',))
        elif not entry.get('why'):
            stale.append(where + ('this exemption states no reason',))
        elif reach and not entry.get('hits') and not any(excused([dict(entry)], system, *one) for one in every):
            stale.append(where + ('this exemption names no branch',))
        elif not reach and not entry.get('hits'):
            stale.append(where + ('this exemption excuses no unreached branch',))
    for fault in sorted(missed + macros + stale):
        print('%s: %s' % (fault[0], fault[3]) if fault[3] == unprobed.SAYS else '%s:%d:%d: %s' % fault)
    print('branches: %d branches, %d reached%s'
          % (total, total - len(outcomes), ', %d exempt' % exempt if exempt else ''))
    if missed or macros or stale:
        whole = sum(fault[3] == unprobed.SAYS for fault in macros)
        die('branches not reached: %d; branches not measured: %d%s' % (
            len(missed), len(macros) - whole, '; files with no probe: %d' % whole if whole else ''))
