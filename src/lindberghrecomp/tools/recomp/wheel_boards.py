"""Connect the game's wheel board code to the runtime (or2_board.h).

Every generated line ends with the address of its instruction, so these edits
look for addresses. An edit that does not match is left out with a note: the
build goes on, and wheels still have the physics forces.
"""
import re

ADDRESS = re.compile(r'/\* ([0-9A-Fa-f]{8}): ?(.*?) ?\*/\s*$')


def _rows(path):
    return path.read_text(encoding='utf-8').splitlines(keepends=True)


def _address(row):
    m = ADDRESS.search(row)
    return int(m[1], 16) if m else None


def _first(rows, address):
    return next((i for i, row in enumerate(rows) if _address(row) == address), None)


def any_view(rows):
    """The game sends no forces in some camera views. Skip that check."""
    start, end = _first(rows, 0x08105317), _first(rows, 0x0810533B)
    if start is None or end is None or not start < end:
        return False
    if any(row.startswith('}') for row in rows[start:end]):
        return False            # not one function
    rows[end:end] = ['or2_view:;\n']
    rows[start:start] = ['    { extern int or2_board_any_view(void); if(or2_board_any_view()) goto or2_view; }\n']
    return True


def shorten(rows, constant, frames):
    """Cut a wait of the start-up, a 32-bit constant at this address, to 1 frame."""
    text = re.compile(r'\b0x0*%X[uU]?\b' % frames, re.I)
    start = next((i for i, row in enumerate(rows)
                  if (a := _address(row)) is not None and constant - 6 <= a < constant
                  and text.search(ADDRESS.search(row)[2])), None)
    if start is None:
        return False
    # A compare merged into its jump has its constant on the jump's line.
    for i in range(start, min(start + 4, len(rows))):
        code, mark, note = rows[i].rpartition('/*')
        if mark and text.search(code):
            rows[i] = text.sub('0x1u', code) + mark + note
            return True
    return False


def menu_sound(rows):
    """Tell the wheel which menu sound the game plays: SoundPlay's PlayCue."""
    at = _first(rows, 0x080DA8D6)
    if at is None:
        return False
    rows[at:at] = ['    { extern void or2_cue(unsigned,unsigned); or2_cue(rd32(R_esp+4u),rd32(R_esp+8u)); }\n']
    return True


def connect(gen):
    for name, edits in (
        ('recomp_funcs_0005.c', [('menu clicks', menu_sound)]),
        ('recomp_funcs_0006.c', [
            ('forces in every view', any_view),
            # 081041D2 is a timeout. At one tick the guest retries before
            # it can read the centre status and goes into DRIVE BOARD ERROR.
            ('short first wait', lambda rows: shorten(rows, 0x08103F7D, 0x5A))])):
        path = gen/name
        rows = _rows(path)
        for title, edit in edits:
            done = edit(rows)
            print('[wheel boards] %s: %s' % (title, 'added' if done else 'NOT FOUND, left out'), flush=True)
        path.write_text(''.join(rows), encoding='utf-8', newline='\n')
