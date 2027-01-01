# ouyaRim-Converter: makes the folder "ouyaRim" for the OUYA's USB drive out of the user's own Skyrim (2011 or Special Edition, Steam).
# OpenSK-Vita's converter does the work (scripts/convert_all.py); this asks the questions and lays out what the OUYA needs.
import filecmp, json, os, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(ROOT, 'scripts')]
import convert_all
import opensk_install as inst

WORK, DATA, NEW = (os.path.join(ROOT, n) for n in ('Work', 'ouyaRim', 'ouyaRim-new-only'))
ANSWERS = os.path.join(ROOT, 'answers.json')  # of a run that has not come to its end: the next one goes on with them
STEPS = {
    'records': 'Items, people, quests', 'scripts': 'Scripts', 'questai': 'What people do', 'env': 'Weather and sky',
    'world': 'The world, first pass', 'anims': 'Movements', 'horses': 'Horses', 'werewolf': 'Werewolf', 'killmoves': 'Killing blows',
    'tails': 'Tails of Khajiit and Argonians', 'actors': 'People and animals', 'player': 'The player', 'doors': 'Doors',
    'meshes': 'Models and textures', 'world2': 'The world, second pass', 'waters': 'Rivers and lakes', 'lodblk': 'Distant land',
    'collision': 'Solid shapes', 'navmesh': 'Paths', 'chargen': 'Character creation', 'wardrobe': 'Clothes and armour', 'audio': 'Sounds and music',
    'voices': 'Voices', 'effects': 'Snow, fire, magic', 'ui': 'Menus', 'worldmap': 'World map', 'lodsnow': 'Snow in the distance',
    'occmesh': 'Hidden things', 'actorlod': 'People in the distance', 'textail': 'Small textures', 'relayout': 'Arranging the files',
    'atsolid': 'Leaves and grass', 'film': 'The film with the logo', 'pvs': 'What is in view in the cities', 'physics': 'Movable things'}


class Stop(Exception):
    pass


def ask(text, answers, default=1):
    """a question with numbered answers: the number of the one chosen, from 1"""
    print('\n' + text)
    for i, a in enumerate(answers, 1):
        print('  %d = %s' % (i, a))
    while True:
        s = input('Type a number, just Enter = %d: ' % default).strip()
        if not s:
            return default
        if s.isdigit() and 1 <= int(s) <= len(answers):
            return int(s)
        print('Please type a number from 1 to %d.' % len(answers))


def ask_folder(text):
    print('\n' + text + '\nYou can drag the folder into this window with the mouse. Just Enter = stop.')
    s = input('Folder: ').strip()
    if not s:
        raise Stop('Stopped.')
    return inst.clean_path(s)


def skyrim_problem(p):
    """'' when p is Skyrim's Data folder with all that is needed, else what is wrong with it"""
    ok, why = inst.check_skyrim(p)
    return '' if ok else 'That does not work: ' + why


def find_skyrim():
    good = []
    for p in inst.skyrim_candidates():
        if not skyrim_problem(p) and not any(os.path.samefile(p, q) for q in good):
            good.append(p)
    good.sort(key=convert_all.special_edition)  # the game of 2011 first
    if len(good) > 1:
        return good[ask('There is more than one Skyrim here. Which one?\nOn the OUYA they look the same: the pictures get the size of 2011.',
                        [inst.with_edition(p) for p in good]) - 1]
    if good:
        return good[0]
    p = ask_folder('Skyrim was not found by itself. Where is its folder "Data"?\n'
                   'Usually: C:\\Program Files (x86)\\Steam\\steamapps\\common\\Skyrim\\Data')
    while True:
        if os.path.isfile(os.path.join(p, 'Data', 'Skyrim.esm')):
            p = os.path.join(p, 'Data')
        e = skyrim_problem(p)
        if not e:
            return p
        p = ask_folder(e)


def find_language(data):
    have = convert_all.found_languages(data)
    if not have:
        raise Stop('The texts are missing in the folder "Strings" of Skyrim. Please let Steam verify the integrity of the game files.')
    spoken = convert_all.voice_language(data) if convert_all.special_edition(data) else ''  # it brings the texts of all, the voices of one
    return have[0] if len(have) == 1 else have[ask(
        'Which language for menus and texts? The voices of your Skyrim are in %s.' % spoken if spoken else 'Which language?', have) - 1]


def need_programs():
    b = os.path.join(ROOT, 'bin')
    miss = [t + inst.EXE for t in convert_all.CONVERTERS if not os.path.isfile(os.path.join(b, t + inst.EXE))]
    if miss:
        raise Stop('Programs are missing in the folder "bin": ' + ', '.join(miss) + '\n\n'
                   'If you unpacked the whole ZIP file, your virus scanner has probably removed them. ReadMe.txt says how to check\n'
                   'the download and what to do. Then start the converter again.')


def need_ffmpeg():
    if inst.find_ffmpeg():
        return
    if inst.winget() and ask('Music and voices need the program ffmpeg, which is missing. Shall Windows download and install it now?',
                             ['Yes', 'No, stop']) == 1:
        print('Installing ffmpeg, this can take a few minutes ...', flush=True)
        if inst.install_ffmpeg_winget()[0]:
            return
    raise Stop('ffmpeg is missing. Please open a "Command Prompt" window and type:\n\n'
               '  winget install Gyan.FFmpeg\n\nThen start the converter again.')


def convert(data, lang, addons, voices):
    """into Work; what an interrupted run has finished stays"""
    job = [sys.executable, '-X', 'utf8', os.path.join(ROOT, 'scripts', 'convert_all.py'), '--data', data, '--out', WORK, '--lang', lang,
           '--dlc', 'auto' if addons else 'none']
    if not voices:
        job += ['--no-extra-voices', '--redo', 'voices']  # takes no time, and what an earlier run made of them goes
    t0, last, log, begun, kept, step = time.time(), [], '', 0, 0, None  # step: begun, but perhaps there is nothing to do for it
    p = subprocess.Popen(job, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1, encoding='utf-8', errors='replace',
                         env=inst.child_env())
    try:
        for line in p.stdout:
            line = line.rstrip('\r\n')
            w = line.split(' ')
            if line.startswith('@@ STAGE'):
                begun += 1  # (several run at the same time, so they do not begin in the order of their own numbers)
                step = w
            elif line.startswith('@@ SKIP'):
                kept, step = kept + 1, None
            elif step:
                print('  %s  Step %d of %s: %s' % (inst.hms(time.time() - t0), begun, step[3], STEPS.get(step[4], ' '.join(step[5:]))), flush=True)
                if step[4] == 'pvs':
                    print('           (This one ends last: some minutes on the graphics card, an hour or more without a suitable one.\n'
                          '           The game runs without it, a little slower in the cities. If it takes too long, close this window:\n'
                          '           the next start can finish without it.)', flush=True)
                step = None
            if not line.startswith('@@ '):
                last = (last + [line])[-12:]
            elif w[1] == 'FAIL':
                log = ' '.join(w[3:])
        bad = p.wait()
    except KeyboardInterrupt:
        p.wait()  # it has had the key as well, and puts away what is half done
        raise
    if bad or not inst.read_manifest(WORK)[1]:
        raise Stop('The conversion did not finish.\n\n' + '\n'.join(last) + ('\n\nThere is more in: ' + log if log else '') +
                   '\n\nThe next start goes on from here.')
    if kept:
        print('  %d of %d steps were done already.' % (kept, begun))


def can_link():
    """two names for one file (NTFS): the finished folder then takes no space beside Work"""
    a, b = os.path.join(ROOT, 'link-test.tmp'), os.path.join(ROOT, 'link-test-2.tmp')
    try:
        open(a, 'wb').close()
        os.link(a, b)
        return True
    except OSError:
        return False
    finally:
        for f in (a, b):
            if os.path.isfile(f):
                os.remove(f)


def link(src, dst):
    try:
        os.link(src, dst)
    except OSError:
        shutil.copyfile(src, dst)


def same(a, b):
    return os.path.isfile(a) and (os.path.samefile(a, b) or filecmp.cmp(a, b, False))


def lay_out():
    """Work's finished files become the folder ouyaRim; ouyaRim-new-only holds what is not as it was there before"""
    files = inst.read_manifest(WORK)[0]
    for f, size in files.items():
        p = os.path.join(WORK, f)
        if not os.path.isfile(p) or os.path.getsize(p) != size:
            raise Stop('%s is missing in the folder "Work" or is not complete. Please start the converter again.' % f)
    names = sorted(files) + [inst.MANIFEST]
    new = DATA + '-unfinished'
    shutil.rmtree(new, True)
    shutil.rmtree(NEW, True)
    os.makedirs(new)
    for f in names:
        link(os.path.join(WORK, f), os.path.join(new, f))
    total = sum(os.path.getsize(os.path.join(new, f)) for f in names)
    if not os.path.isdir(DATA):
        os.rename(new, DATA)
        return total
    print('\nComparing with the data so far ...', flush=True)
    changed = [f for f in names if not same(os.path.join(DATA, f), os.path.join(new, f))]
    gone = [f for f in sorted(os.listdir(DATA)) if f not in names and f.lower().endswith(inst.PAK_EXT)]
    for f in os.listdir(DATA):  # saves, if somebody plays from here or copied them back: they are not ours
        if f not in names and f not in gone:
            os.rename(os.path.join(DATA, f), os.path.join(new, f))
    shutil.rmtree(DATA)
    os.rename(new, DATA)
    if not [f for f in changed if f != inst.MANIFEST] and not gone:
        print('\nThe data is the same as before. There is nothing to copy to the USB drive.')
        return total
    os.makedirs(NEW)
    for f in changed:
        link(os.path.join(DATA, f), os.path.join(NEW, f))
    print('\nIs the data so far on your USB drive already? Then it is enough to copy what is in "ouyaRim-new-only" (files: %d, together\n'
          '%d MB) into the folder "ouyaRim" there.' % (len(changed), sum(os.path.getsize(os.path.join(NEW, f)) for f in changed) // 1000000))
    if gone:
        print('Please delete these files in the folder "ouyaRim" on the USB drive: ' + ', '.join(gone))
    return total


def last_answers():
    try:
        with open(ANSWERS, encoding='utf-8') as f:
            a = json.load(f)
        if not skyrim_problem(a['data']) and a['lang'] in convert_all.found_languages(a['data']):
            return {k: a[k] for k in ('data', 'lang', 'addons', 'voices')}
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return None


def questions():
    data = find_skyrim()
    lang = find_language(data)
    there = [name for _, name in convert_all.dlcs_there(data)]
    addons = bool(there) and ask('Your Skyrim has add-ons: %s. Do you want them on the OUYA, too?\n'
                                 'They take about 2.5 GB. A saved game made with them needs them from then on.' % ', '.join(there),
                                 ['Yes', 'No']) == 1
    voices = ask('Do you want the voices of all people? They take about %s GB.\n'
                 'Without them most people outside Riverwood and Whiterun are silent, but the subtitles are there.' %
                 ('3.4' if addons else '2.8'), ['Yes', 'No']) == 1
    return {'data': data, 'lang': lang, 'addons': addons, 'voices': voices}


def main():
    print('ouyaRim-Converter %s\n' % inst.release_version())
    print('It makes the folder "ouyaRim" for the USB drive of your OUYA from your own Skyrim.\nYour Skyrim is only read, never changed.')
    need_programs()
    files, _ = inst.manifest_state(WORK)
    a = last_answers()
    if files and inst.optional_pending(WORK):
        if ask('The last run has made everything but the tables of what is in view in the walled cities. The game runs\n'
               'without them, a little slower in the cities.', ['Go on and make them, too', 'Finish without them']) == 2:
            done(lay_out())
            return
    elif a and ask('The last run was stopped before its end: %s, %s.' % (inst.with_edition(a['data']), a['lang']),
                   ['Go on with it', 'Answer the questions again']) == 2:
        a = None
    a = a or questions()
    data, lang, addons, voices = a['data'], a['lang'], a['addons'], a['voices']
    there = [name for _, name in convert_all.dlcs_there(data)]
    need_ffmpeg()
    print('\nSkyrim:   %s\nLanguage: %s\nAdd-ons:  %s' % (inst.with_edition(data), lang, ', '.join(there) if addons else 'none'))
    size = 10 if addons else 8
    have = sum(os.path.getsize(os.path.join(d, f)) for d, _, names in os.walk(WORK) for f in names) >> 30  # of an earlier run
    need = max(4, size + 11 - have) + (0 if can_link() else size)
    free = shutil.disk_usage(ROOT).free >> 30
    if free < need:
        raise Stop('Only %d GB are free on this drive, %d are needed. Please move the whole folder of the converter\n'
                   'to a drive with more space.' % (free, need))
    with open(ANSWERS, 'w', encoding='utf-8') as f:
        json.dump(a, f)
    print('\nConverting, from a few minutes to half an hour. Several steps run at the same time.\n'
          'You can close this window at any time, the next start goes on where it stopped.\n', flush=True)
    convert(data, lang, addons, voices)
    done(lay_out())


def done(total):
    if os.path.isfile(ANSWERS):
        os.remove(ANSWERS)
    print('\nDone: %d MB in\n  %s\n\nCopy the folder "ouyaRim" to the top level of the USB drive, not into another folder.\n'
          'Is there one already? Then copy into it and keep its folder "saves": your saved games are in there.' % (total // 1000000, DATA))
    print('You can delete the folder "Work" when everything is on the USB drive. With it, a later run only makes what is new.\n'
          'This data comes from your Skyrim. Please do not share it.')


if __name__ == '__main__':
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(errors='replace')
    try:
        main()
    except Stop as e:
        print('\n' + str(e))
        sys.exit(1)
    except (KeyboardInterrupt, EOFError):
        print('\nStopped. The next start goes on from here.')
        sys.exit(1)
    except OSError as e:
        print('\nA file could not be read or written:\n%s' % e)
        sys.exit(1)
