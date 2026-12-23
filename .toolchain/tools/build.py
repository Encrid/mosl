# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import ast
import functools
import graphlib
import json
import os
import platform
import shutil
import stat
import sys
import zipfile
from pathlib import Path

import fetch
import shared
import take
from shared import die, expand, expanded, files, known, located, run, sha256

CACHES = {'ZIG_GLOBAL_CACHE_DIR': 'global', 'ZIG_LOCAL_CACHE_DIR': 'local'}
RUNNERS = ('mpbt', 'zig')
MARKS = {'source': '\x01source\x01', 'object': '\x01object\x01', 'deps': '\x01deps\x01'}
INPUT = '\x01input\x01'
SYSTEM_READ = ('NDEBUG',)


def tools(config, values):
    for name, path in config.get('tools', {}).items():
        found = shutil.which(located(path, values)) or die('the tool %s is not at %s' % (name, expand(path, values)))
        values[name] = Path(found).as_posix()


def leb(n):
    return bytes((n >> shift & 0x7f) | (0x80 if n >> shift + 7 else 0) for shift in range(0, max(n.bit_length(), 1), 7))


def rooted(values):
    root = Path(values['root'])
    return dict(values, sources=[(root / path).as_posix() for path in values['sources']],
                include=['-I' + (root / path[2:]).as_posix() for path in values['include']],
                output=(root / values['output']).as_posix(),
                objects=[(root / path).as_posix() for path in values['objects']],
                link=[(root / path).as_posix() for path in values['link']],
                archives=[(root / path).as_posix() for path in values['archives']])


def run_in(step, values):
    root, folder = Path(values['root']), located(step['cwd'], values)
    if not folder.is_dir():
        die('%s is not there, and a step of %s runs in it' % (folder.as_posix(), values['name']))
    caches = {name: str(root / os.environ[name]) for name in CACHES}
    run(expanded(step['run'], rooted(values)), folder, dict(os.environ, **caches))


def do(step, values, unstamped):
    root = Path(values['root'])
    if 'run' in step and 'cwd' in step:
        run_in(step, values)
    elif 'run' in step:
        run(expanded(step['run'], values), values['root'])
    if 'section' in step and not unstamped:
        name = step['section'].encode('utf-8')
        content = leb(len(name)) + name + expand(step['text'], values).encode('utf-8')
        with open(values['output'], 'ab') as f:
            f.write(b'\0' + leb(len(content)) + content)
    if 'contains' in step and expand(step['contains'], values).encode('utf-8') not in Path(values['output']).read_bytes():
        die('%s does not hold %r' % (values['output'], expand(step['contains'], values)))
    if 'copy' in step:
        shutil.copyfile(*[root / path for path in expanded(step['copy'], values)])
    if 'rename' in step:
        os.replace(*[root / path for path in expanded(step['rename'], values)])


def put(path, source):
    data = source.read_bytes()
    if not path.is_file() or path.read_bytes() != data:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    path.chmod(stat.S_IMODE(source.stat().st_mode) | stat.S_IWUSR)


def moved(path, tree):
    if tree and (path.split('/', 1)[0] in ('src', 'include') or (Path(tree) / path).exists()):
        return (Path(tree) / path).as_posix()
    return path


def output_of(config, values, artifact):
    mine = dict(values)
    if 'target' in artifact:
        mine.update(config['targets'][artifact['target']], target=artifact['target'])
    mine['name'] = expand(artifact['name'], mine)
    return mine, Path(values['out']) / artifact.get('folder', '') / expand(config['kinds'][artifact['kind']]['output'], mine)


def planned(config, values, artifact, tree=None):
    kind = config['kinds'][artifact['kind']]
    mine, output = output_of(config, values, artifact)
    name = mine['name']
    sources = files(Path(values['root']), expanded(artifact['sources'], mine))
    if not sources:
        die('no file matches the sources of %s' % name)
    work = Path(values['out']) / 'obj' / output.relative_to(values['out'])
    included = expanded(artifact.get('include', []), mine)
    mine.update(sources=[moved(source, tree) for source in sources], output=output.as_posix(), work=work.as_posix(),
                plain=sources, plain_include=['-I' + folder for folder in included],
                defines=['-D' + define for define in expanded(artifact.get('defines', []), mine)],
                include=['-I' + moved(folder, tree) for folder in included],
                link=expanded(artifact.get('link', []), mine), archives=expanded(artifact.get('archives', []), mine),
                manifest=expanded(artifact.get('manifest', []), mine),
                objects=[])
    mine['inputs'] = ['--embed-dir=' + folder for folder in dict.fromkeys(Path(file).parent.as_posix() for file in read(artifact, mine))]
    if tree:
        mine['tree'] = Path(tree).as_posix()
    mine['flags'] = expanded(kind.get('flags', []) + (kind.get('probed', []) if tree else []) + artifact.get('flags', []),
                             mine)
    return kind, mine


def read(artifact, mine):
    return expanded(artifact.get('inputs', []), mine)


def built(config, values, artifact, tree=None):
    kind, mine = planned(config, values, artifact, tree)
    name, output, work = mine['name'], Path(mine['output']), Path(mine['work'])
    for file in read(artifact, mine):
        if not Path(file).is_file():
            die('%s is not there, and %s reads it' % (file, name))
    output.parent.mkdir(parents=True, exist_ok=True)
    work.parent.mkdir(parents=True, exist_ok=True)
    missing = [file for file in mine['link'] + mine['archives'] if not Path(file).is_file()]
    if missing and 'unlinked' not in kind:
        die('%s is not there, and %s is linked with it' % (missing[0], name))
    if missing:
        print('compiled, not linked: %s: %s is not there' % (name, missing[0]))
    compiled(kind, mine)
    for step in kind['unlinked' if missing else 'steps']:
        do(known(step, 'step', artifact['kind']), mine, artifact.get('unstamped', False))
    if missing:
        return name, []
    wrote(name, output)
    besides = [Path(file) for file in expanded(artifact.get('beside', []), mine)]
    for file in besides:
        put(output.parent / file.name, file)
    return name, [output] + [output.parent / file.name for file in besides]


def wrote(name, output):
    if not Path(output).is_file():
        die('the steps of %s wrote no %s' % (name, Path(output).name))


def compiled(kind, mine):
    if 'each' not in kind:
        return
    root, folder = Path(mine['root']).resolve(), Path(mine['work']).resolve()
    folder.mkdir(parents=True, exist_ok=True)
    folder = folder.relative_to(root) if folder.is_relative_to(root) else folder
    for number, source in enumerate(mine['sources']):
        made = folder / ('%d.o' % number)
        each = dict(mine, source=source, object=made.as_posix(), deps=made.with_suffix('.d').as_posix())
        do(known(kind['each'], 'step', mine['name']), each, True)
        mine['objects'].append(made.as_posix())


def runner(config):
    chosen = config.get('build', {}).get('runner', 'zig')
    if chosen not in RUNNERS:
        die('[build] runner: %s is not a runner: %s' % (chosen, ' '.join(RUNNERS)))
    return chosen


def specified(config, values, artifact, tree=None):
    kind, mine = planned(config, values, artifact, tree)
    spec = Path(mine['work'] + '.json')
    spec.parent.mkdir(parents=True, exist_ok=True)
    Path(mine['output']).parent.mkdir(parents=True, exist_ok=True)
    stated = {name: value for name, value in mine.items() if name != 'jobs'}
    text = json.dumps({'kind': kind, 'kind_name': artifact['kind'], 'values': stated, 'unset': shared.UNSET,
                       'unstamped': artifact.get('unstamped', False), 'inputs': len(read(artifact, mine))},
                      sort_keys=True)
    if not spec.is_file() or spec.read_text(encoding='utf-8') != text:
        spec.write_text(text, encoding='utf-8')
    Path(mine['work'] + '.said').unlink(missing_ok=True)
    return kind, mine, spec


def arg(kind, value, prefix=''):
    return {'kind': kind, 'prefix': prefix, 'value': str(value)}


def changed_in(root, tree, memo):
    known = ('changed', tree)
    if known not in memo:
        memo[known] = {path for path in tree.rglob('*') if path.is_file()
                       and not ((root / path.relative_to(tree)).is_file()
                                and (root / path.relative_to(tree)).read_bytes() == path.read_bytes())}
    return memo[known]


def reach(root, source, flags, memo):
    import rewrite
    dirs, _, forced = rewrite.split(root, flags)
    if not all(path.is_file() for path in forced):
        return None
    found = [rewrite.reached(one, dirs, memo) for one in [rewrite.full(root / source)] + forced]
    return None if None in found else tuple(sorted({path for one in found for path in one}))


def system_read(flag):
    name = flag[2:].split('=', 1)[0]
    return name.startswith('_') or name in SYSTEM_READ


def shaped(mine, number, memo):
    import rewrite
    root, source, plain = rewrite.full(mine['root']), mine['sources'][number], mine['plain'][number]
    include = mine['include']
    reached = reach(root, source, include + mine['flags'], memo)
    if (source, include) != (plain, mine['plain_include']) and not mine['inputs'] and reached is not None:
        changed = changed_in(root, rewrite.full(root / mine['tree']), memo)
        if not changed.intersection(reached):
            source, include = plain, mine['plain_include']
            reached = reach(root, source, include + mine['flags'], memo)
    defines = [one for one in mine['defines'] if reached is None or system_read(one) or rewrite.used(one, reached, memo)]
    return source, include, defines


def object_names(sources):
    names = [Path(source).name for source in sources]
    return [name if names.count(name) == 1 else '%d_%s' % (number, name) for number, name in enumerate(names)]


def marked(item, source, name):
    for mark, kind, value in (('source', 'file', source), ('object', 'output', name + '.o'), ('deps', 'deps', name + '.d')):
        if item.endswith(MARKS[mark]):
            return arg(kind, value, item[:-len(MARKS[mark])])
    if INPUT in item:
        return arg('folder', item.split(INPUT)[1], item.split(INPUT)[0])
    return arg('text', item)


def makers_of(artifact, mine, makers, index):
    found = []
    for file in read(artifact, mine):
        maker = makers.get(Path(file).resolve())
        if maker is None or int(maker[1:]) >= index:
            die('%s is not there, and %s reads it' % (file, mine['name']))
        found.append(maker)
    return list(dict.fromkeys(found))


@functools.cache
def reached_modules(start):
    found, waiting, here = set(), [Path(start).stem], Path(start).parent
    while waiting:
        name = waiting.pop()
        path = here / (name + '.py')
        if name in found or not path.is_file():
            continue
        found.add(name)
        try:
            tree = ast.parse(path.read_text(encoding='utf-8'))
        except (SyntaxError, UnicodeDecodeError, ValueError):
            continue
        waiting += [alias.name for node in ast.walk(tree) if isinstance(node, ast.Import) for alias in node.names]
        waiting += [node.module for node in ast.walk(tree) if isinstance(node, ast.ImportFrom) and node.module]
    return sorted((here / (name + '.py')).as_posix() for name in found)


def own_modules():
    return reached_modules(Path(__file__).resolve().as_posix())


def filled(text, values, seen=()):
    for m in shared.NAME.finditer(text):
        value = values.get(m.group(1))
        if value is None or m.group(1) in seen or isinstance(value, list) and m.group(2) is None:
            return False
        if not all(filled(str(one), values, seen + (m.group(1),)) for one in
                   (value if isinstance(value, list) else [value])):
            return False
    return True


def filled_items(items, values):
    out = []
    for item in items:
        whole = shared.NAME.fullmatch(item)
        if whole and whole.group(2) is None and isinstance(values.get(whole.group(1)), list):
            out += filled_items(values[whole.group(1)], values)
        elif filled(item, values):
            out.append(expand(item, values))
    return out


def named_files(steps, mine, root, out, given):
    found = []
    for step in steps:
        if 'run' not in step or not filled(step.get('cwd', ''), mine):
            continue
        folder, values = root / expand(step.get('cwd', ''), mine), rooted(mine) if 'cwd' in step else mine
        for item in filled_items(step['run'], values)[1:]:
            near = Path(os.path.normpath(folder / item)).as_posix()
            if near in given:
                found.append(near)
                continue
            if not os.path.isfile(near):
                continue
            path = Path(near).resolve()
            if not path.is_relative_to(out):
                found.append(path.as_posix())
    return list(dict.fromkeys(found))


def artifact_step(plan, index, makers, values, memo):
    artifact, kind, mine, spec = plan
    root, out = Path(values['root']).resolve(), Path(values['out']).resolve()
    steps = []
    name = mine['name']
    links = [Path(file).resolve() for file in mine['link'] + mine['archives']]
    missing = [file for file, path in zip(mine['link'] + mine['archives'], links)
               if path not in makers and not path.is_file()]
    if missing and 'unlinked' not in kind:
        die('%s is not there, and %s is linked with it' % (missing[0], name))
    if missing:
        print('compiled, not linked: %s: %s is not there' % (name, missing[0]))
    objects, inputs = [], makers_of(artifact, mine, makers, index)
    marks = dict(mine, inputs=['--embed-dir=' + INPUT + maker for maker in inputs], **MARKS)
    names = object_names(mine['plain']) if 'each' in kind else []
    for number in range(len(mine['sources']) if 'each' in kind else 0):
        source, include, defines = shaped(mine, number, memo)
        argv = expanded(kind['each']['run'], dict(marks, include=include, defines=defines))
        steps.append({'name': 'c%d_%d' % (index, number), 'program': argv[0], 'cwd': root.as_posix(),
                      'args': [marked(item, source, names[number]) for item in argv[1:]]})
        objects.append(arg('made', 'c%d_%d' % (index, number)))
    tool = Path(__file__).resolve().as_posix()
    args = [arg('file', tool), arg('text', '--one'), arg('file', spec.resolve().as_posix())]
    args += [arg('input', module) for module in own_modules() if module != tool]
    args += objects
    args += [arg('made', makers[path]) if path in makers else arg('file', path.as_posix()) for path in ([] if missing else links)]
    args += [arg('folder', maker) for maker in inputs]
    inputs = [(root / source).as_posix() for source in mine['sources']] + expanded(mine.get('runtime', []), mine)
    args += [arg('input', Path(root / item).as_posix()) for item in inputs]
    key = 'unlinked' if missing else 'steps'
    given = {item['value'] for item in args}
    named = named_files(kind.get(key, []), mine, root, out, given)
    named += [module for path in named if path.endswith('.py') for module in reached_modules(path)
              if not Path(module).is_relative_to(out)]
    args += [arg('input', path) for path in dict.fromkeys(named) if path not in given]
    args += [arg('text', 'unlinked' if missing else 'steps'), arg('output', Path(mine['output']).name)]
    step = {'name': 'a%d' % index, 'program': Path(sys.executable).as_posix(), 'cwd': root.as_posix(), 'args': args}
    if not missing:
        step['install'] = Path(mine['output']).resolve().relative_to(out).as_posix()
    steps.append(step)
    return steps, missing


def graphed(config, values, chosen, tree=None):
    if not chosen:
        return []
    root, out = Path(values['root']).resolve(), Path(values['out']).resolve()
    plans = [(artifact,) + specified(config, values, artifact, tree) for artifact in chosen]
    makers = {Path(mine['output']).resolve(): 'a%d' % index for index, (_, _, mine, _) in enumerate(plans)}
    steps, done, memo = [], [], {}
    for index, plan in enumerate(plans):
        more, missing = artifact_step(plan, index, makers, values, memo)
        steps += more
        done.append((plan[0], plan[2], missing))
    graph = out / 'obj' / 'graph.json'
    graph.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps({'steps': steps}, sort_keys=True)
    if not graph.is_file() or graph.read_text(encoding='utf-8') != text:
        graph.write_text(text, encoding='utf-8')
    caches = {name: str(root / os.environ[name]) for name in CACHES}
    run([values['zig'], 'build', '-j%d' % values['jobs'], '--build-file', (shared.HERE / '.toolchain' / 'graph.zig').as_posix(),
         '--prefix', out.as_posix(), '-Dgraph=' + graph.as_posix()], values['root'], dict(os.environ, **caches))
    found = []
    for artifact, mine, missing in done:
        said = Path(mine['work'] + '.said')
        if said.is_file():
            sys.stdout.write(said.read_text(encoding='utf-8'))
        if missing:
            found.append((mine['name'], []))
            continue
        output = Path(mine['output'])
        besides = [Path(file) for file in expanded(artifact.get('beside', []), mine)]
        for file in besides:
            put(output.parent / file.name, file)
        found.append((mine['name'], [output] + [output.parent / file.name for file in besides]))
    return found


def one(spec, files):
    held = json.loads(Path(spec).read_text(encoding='utf-8'))
    kind, mine = held['kind'], held['values']
    shared.UNSET.update(held['unset'])
    sys.stdout = open(mine['work'] + '.said', 'w', encoding='utf-8')
    count = len(mine['sources']) if 'each' in kind else 0
    linked = 0 if files[-2] == 'unlinked' else len(mine['link']) + len(mine['archives'])
    folders = files[count + linked:count + linked + held['inputs']]
    joined = files[count:count + linked]
    mine.update(objects=files[:count], link=joined[:len(mine['link'])], archives=joined[len(mine['link']):], output=files[-1],
                inputs=['--embed-dir=' + folder for folder in folders])
    for step in kind[files[-2]]:
        do(known(step, 'step', held['kind_name']), mine, held['unstamped'])
    if files[-2] == 'steps':
        wrote(mine['name'], mine['output'])


def packaged(config, values, made):
    out = Path(values['out'])
    lines = ['package %s' % shared.project_name(config), 'target %s' % values['target']]
    lines += ['%s  %s' % (sha256(path.read_bytes()), path.relative_to(out).as_posix()) for path in dict.fromkeys(made)]
    out.mkdir(parents=True, exist_ok=True)
    (out / 'package.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')


def leaked(values, kit):
    folders = {Path(values['root']).resolve(), Path(values['build']).resolve()}
    forms = sorted({form for folder in folders for form in (folder.as_posix(), str(folder))})
    for name in kit:
        data = (Path(values['dist']) / name).read_bytes()
        for form in forms:
            if form.encode('utf-8') in data:
                die('%s holds %s, a path of the machine that built it' % (name, form))


def packed(config, values, kit):
    leaked(values, kit)
    dist = Path(values['dist'])
    zipped = Path(values['build']) / ('%s-%s.zip' % (shared.project_name(config), values['target']))
    with zipfile.ZipFile(zipped, 'w', zipfile.ZIP_DEFLATED) as packing:
        for name in kit:
            packing.write(dist / name, name)
    print(zipped.as_posix())
    print('\n'.join(kit))


def artifacts(config):
    defaults, found = config.get('module', {}), []
    for row in [dict(defaults, **module) for module in config.get('modules', [])] + config.get('artifact', []):
        found += [row] + [dict(row, **variant) for variant in row.get('variants', [])]
    rank = ranked(config)
    return sorted(found, key=lambda artifact: rank.get(artifact.get('part'), 0))


def ranked(config):
    uses = {part: table.get('uses', []) for part, table in config.get('parts', {}).items()}
    try:
        return {part: rank for rank, part in enumerate(graphlib.TopologicalSorter(uses).static_order())}
    except graphlib.CycleError as cycle:
        die('the uses of the parts make a cycle: %s' % ' '.join(cycle.args[1]))


def path_defines(config):
    found = ['BUILT_DIR="{out}/built"', 'BUILT_SUFFIX="{library}"']
    for artifact in artifacts(config):
        if artifact.get('kind') != 'library' or not artifact.get('path'):
            continue
        macro = artifact['name'].upper().replace('-', '_') + '_PATH'
        place = '/'.join(part for part in (artifact.get('folder'), artifact['name']) if part)
        found.append('%s="{out}/%s{library}"' % (macro, place))
    return found


def archives(config, values):
    out = Path(values['out'])
    found = []
    for artifact in artifacts(config):
        if not artifact.get('test') and artifact['kind'] == 'archive':
            found.append(Path(planned(config, values, artifact)[1]['output']).relative_to(out))
    return found


def prove(config, values):
    proof = config.get('package', {}).get('proof')
    if not proof:
        return
    clean = Path(values['out']) / 'proof'
    shutil.rmtree(clean, ignore_errors=True)
    zipped = Path(values['build']) / ('%s-%s.zip' % (shared.project_name(config), values['target']))
    with zipfile.ZipFile(zipped) as packing:
        packing.extractall(clean)
    included = clean / 'include'
    includes = [included.as_posix()]
    includes += sorted(sub.as_posix() for sub in included.rglob('*') if sub.is_dir())
    includes += expanded(config['package'].get('include', []), values)
    artifact = {'name': 'proof', 'kind': 'program', 'sources': [proof],
                'include': includes,
                'link': [(clean / name).as_posix() for name in archives(config, values)]
                + expanded(config['package'].get('link', []), values)}
    _, made = built(config, dict(values, out=(clean / 'host').as_posix()), artifact)
    if values['target'] == shared.this_target(config['targets']):
        run([made[0].as_posix()], values['root'])
    print('package proof: %s %s' % (shared.project_name(config),
          'ran' if values['target'] == shared.this_target(config['targets']) else 'built'))


def composed(config, values, leave):
    dist, out, root, kit = Path(values['dist']), Path(values['out']), Path(values['root']), {}
    for artifact in artifacts(config):
        if artifact.get('test'):
            continue
        _, mine = planned(config, values, artifact)
        outs = [Path(mine['output'])] + [Path(file) for file in expanded(artifact.get('beside', []), mine)]
        for path in outs:
            kit[path.name] = path
    for table in config.get('compose', {}).values():
        if not isinstance(table, dict):
            continue
        start, into = located(table.get('from', ''), values), expand(table.get('into', ''), values)
        for name in files(start, table.get('headers', [])):
            kit[(Path(into) / name).as_posix()] = start / name
        for asset in table.get('assets', []):
            kit[Path(asset).name] = out / asset
    named = ['third_party/%s/license' % folder for folder in config.get('third_party', ['*'])]
    missing = [name for name in named if '*' not in name and not (root / name).is_file()]
    if missing:
        die('%s is not there, and the deliverable needs it' % missing[0])
    for name in files(root, ['license'] + named):
        kit[name] = root / name
    if config.get('readme') and (root / config['readme']).is_file():
        kit['readme.md'] = root / config['readme']
    if leave is not None:
        if leave not in kit:
            die('--leave %s: the deliverable holds no %s' % (leave, leave))
        del kit[leave]
    for name, source in kit.items():
        put(dist / name, source)
    print('\n'.join(kit))
    return list(kit)


def part_table(config, part):
    parts = config.get('parts', {})
    for name in [part] + parts.get(part, {}).get('uses', []):
        if name not in parts:
            die('no part %s; the parts: %s' % (name, ' '.join(parts)))
    table = known(parts[part], 'part', '[parts.%s]' % part)
    missing = [key for key in ('name', 'folder', 'uses', 'third_party') if key not in table]
    if missing:
        die('[parts.%s] states no %s' % (part, missing[0]))
    return table


def owned(config):
    parts = config.get('parts', {})
    for part in parts:
        part_table(config, part)
    tables = [(artifact['name'], artifact) for artifact in artifacts(config)]
    tables += [('[compose.%s]' % name, table) for name, table in config.get('compose', {}).items()
               if isinstance(table, dict)]
    for name, table in tables:
        if parts and 'part' not in table:
            die('%s states no part, and the project has parts' % name)
        if 'part' in table and table['part'] not in parts:
            die('%s states the part %s, and [parts] does not have it' % (name, table['part']))


def needed(config, parts):
    found, waiting = set(), list(parts)
    while waiting:
        part = waiting.pop()
        if part not in found:
            found.add(part)
            waiting += part_table(config, part)['uses']
    return found


def kept(config, parts):
    return dict(config, module={}, modules=[],
                artifact=[dict(artifact, variants=[]) for artifact in artifacts(config) if artifact.get('part') in parts],
                compose={name: table for name, table in config.get('compose', {}).items()
                         if isinstance(table, dict) and table.get('part') in parts})


def viewed(config, part):
    table = part_table(config, part)
    return dict(kept(config, {part}), project={'name': table['name']}, package=table.get('package', {}),
                third_party=table['third_party'], readme='docs/usage/%s.md' % table['folder'])


def views(config, parts):
    return [viewed(config, part) for part in parts or config.get('parts', {})] or [config]


def joined(args):
    config = shared.config(args.root)
    target = args.target or shared.this_target(config['targets']) or die('no target runs here: name one')
    build = Path(shared.variables(config, args, target, '')['build'])
    for part in args.part or []:
        name = part_table(config, part)['name']
        zips = {each: build / ('%s-%s.zip' % (name, each)) for each in config['targets']}
        missing = [each for each, zipped in zips.items() if not zipped.is_file()]
        if missing:
            die('%s is not there: pack %s for %s first' % (zips[missing[0]].as_posix(), part, missing[0]))
        archive = build / (name + '.zip')
        with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as joining:
            for each, zipped in zips.items():
                with zipfile.ZipFile(zipped) as packing:
                    for member in packing.infolist():
                        copy = zipfile.ZipInfo('%s/%s' % (each, member.filename), member.date_time)
                        copy.external_attr = member.external_attr
                        joining.writestr(copy, packing.read(member), zipfile.ZIP_DEFLATED)
        print(archive.as_posix())


def prepared(args, here=False):
    config = shared.config(args.root, getattr(args, 'toolchain', False))
    home = shared.this_target(config['targets'])
    target = args.target or home or die('no target runs on %s %s: name one' % (platform.system(), platform.machine()))
    if target not in config['targets']:
        die('no target %s; the targets: %s' % (target, ' '.join(config['targets'])))
    if here and target != home:
        die('%s does not run here: build it, and test it where it runs' % target)
    cache, root = (shared.HERE / config['build']['cache']).resolve(), Path(args.root).resolve()
    cache = cache.relative_to(root) if cache.is_relative_to(root) else cache
    os.environ.update({name: str(cache / leaf) for name, leaf in CACHES.items()})
    zig = fetch.zig_found(config['zig']) or die('zig %s is neither fetched nor on the path' % config['zig']['version'])
    values = shared.variables(config, args, target, zig)
    owned(config)
    values['paths'] = path_defines(config)
    return (kept(config, needed(config, args.part)) if args.part else config), values


def ready(args, here=False):
    config, values = prepared(args, here)
    fetch.sources(config, values, False)
    tools(config, values)
    take.take(config, values)
    return config, values


def made(config, values, tree=None, tests=True):
    chosen = [artifact for artifact in artifacts(config) if tests or not artifact.get('test')]
    if runner(config) == 'zig':
        done = graphed(config, values, chosen, tree)
    else:
        done = [built(config, values, artifact, tree) for artifact in chosen]
    packaged(config, values, [path for artifact, (_, paths) in zip(chosen, done) if not artifact.get('test')
                              for path in paths])
    return done


def build(args, here=False, tests=True):
    config, values = ready(args, here)
    return config, values, made(config, values, tests=tests)


def main():
    if sys.argv[1:2] == ['--one']:
        return one(sys.argv[2], sys.argv[3:])
    args = shared.arguments('--leave', pack='--pack', join='--join')
    if args.join:
        return joined(args)
    config, values, made = build(args, tests=False)
    print('\n'.join(paths[0].as_posix() for _, paths in made if paths))
    for view in views(config, args.part):
        kit = composed(view, values, args.leave)
        if args.pack:
            packed(view, values, kit)
            prove(view, values)


if __name__ == '__main__':
    main()
