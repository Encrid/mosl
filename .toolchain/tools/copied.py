# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import ast
import hashlib

from shared import arguments, config, die, report

TOOLS = '.toolchain/tools/'
WRITE = '[copied] %s: write the hash of the file, or a table with the hash of each name'
GONE = '%s is not there, and [copied] lists it'
CHANGED = '%s is not the text that the toolchain tests: take that text back, or bring the change to the toolchain'
SHAPES = (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)
SCOPES = (*SHAPES, ast.Lambda, ast.ListComp, ast.SetComp, ast.DictComp, ast.GeneratorExp)
BINDS = (*SHAPES, ast.ExceptHandler, ast.MatchAs, ast.MatchStar)


def sum_of(text):
    return hashlib.sha256(text.encode('utf-8')).hexdigest()


def body_of(text):
    lines = text.split('\n')
    start = next((at for at, line in enumerate(lines) if not line.startswith('#')), len(lines))
    return '\n'.join(lines[start:])


def own_nodes(node):
    inner = [] if isinstance(node, SCOPES) else ast.iter_child_nodes(node)
    return [node] + [one for child in inner for one in own_nodes(child)]


def places_of(node):
    return node.targets if isinstance(node, ast.Assign) else [
        node.target] if isinstance(node, ast.AnnAssign) else [node]


def names_bound(node):
    found = [one for place in places_of(node) for one in own_nodes(place)]
    found += [one.target for one in own_nodes(node) if isinstance(one, ast.NamedExpr)]
    return {one.name if isinstance(one, BINDS) else one.id for one in found
            if isinstance(one, BINDS) or (isinstance(one, ast.Name) and not isinstance(one.ctx, ast.Load))} - {None}


def names_touched(node):
    found = [one for place in places_of(node) for one in own_nodes(place)]
    return names_bound(node) | {name for one in ast.walk(node) if isinstance(one, ast.Global) for name in one.names} | {
        (one.asname or one.name.split('.')[0]) if isinstance(one, ast.alias) else one.value.id for one in found
        if isinstance(one, ast.alias) or (isinstance(one, (ast.Attribute, ast.Subscript))
                                          and isinstance(one.value, ast.Name))}


def parts_of(text):
    lines, parts, reads, body = text.split('\n'), {}, {}, ast.parse(text).body
    made = {name for node in body for name in names_bound(node)}
    for node in body:
        first = min([node.lineno] + [one.lineno for one in getattr(node, 'decorator_list', [])])
        for name in sorted(names_touched(node) & made):
            parts.setdefault(name, []).append('\n'.join(lines[first - 1:node.end_lineno]))
            reads.setdefault(name, set()).update(one.id for one in ast.walk(node) if isinstance(one, ast.Name))
    return {name: '\n'.join(text) for name, text in parts.items()}, reads


def copy_faults(root, name, listed):
    table = listed if isinstance(listed, dict) else {'': listed}
    if not table or not all(isinstance(one, str) for one in table.values()):
        return [WRITE % name]
    path = root / TOOLS / name
    if not path.is_file():
        return [GONE % (TOOLS + name)]
    text = path.read_text(encoding='utf-8')
    parts = parts_of(text)[0] if isinstance(listed, dict) else {'': body_of(text)}
    return [(CHANGED if part in parts else GONE) % (TOOLS + name + (': ' + part if part else ''))
            for part, stated in table.items() if part not in parts or sum_of(parts[part]) != stated]


def closed(reads, names):
    found, todo = set(), set(names)
    while todo:
        found |= todo
        todo = set().union(*(reads[name] for name in todo)) & set(reads) - found
    return found


def listed_of(root, asked):
    names = {}
    for one in asked:
        file, _, part = one.partition(':')
        names.setdefault(file, set()).add(part)
    lines = []
    for file, wanted in sorted(names.items(), key=lambda one: ('' not in one[1], one[0])):
        path = root / TOOLS / file
        text = path.read_text(encoding='utf-8') if path.is_file() else die('--of: %s is not there' % (TOOLS + file))
        parts, reads = parts_of(text)
        lost = sorted(wanted - {''} - set(parts))
        if lost:
            die('--of: %s has no %s' % (TOOLS + file, ', '.join(lost)))
        lines += ['"%s" = "%s"' % (file, sum_of(body_of(text)))] if '' in wanted else ['', '[copied."%s"]' % file] + [
            '%s = "%s"' % (name, sum_of(parts[name])) for name in sorted(closed(reads, wanted))]
    return ['[copied]'] + lines


def main():
    args = arguments(('--of', str, 'append'))
    if args.of:
        print('\n'.join(listed_of(args.root, args.of)))
        return
    table = config(args.root).get('copied', {})
    count = sum(len(listed) if isinstance(listed, dict) else 1 for listed in table.values())
    report([fault for name, listed in sorted(table.items()) for fault in copy_faults(args.root, name, listed)], count,
           'copied parts')


if __name__ == '__main__':
    main()
