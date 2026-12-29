"""Private evaluator for the derived balance. Only reports cross the agent boundary."""
import random
import struct
from pathlib import Path

ACTIONS = (('start', 0), ('spend', 10), ('spend', 15), ('idle', 0), ('earn', 34))
HOLDOUT = ('spend', 5)


def replay(directory, seed=None, *, collection=False, unavailable=False, validate=False,
           actions=ACTIONS, initial_spent=7, mirror=False, decoy=False, cache=False):
    rng = random.Random(seed)
    earned, purchases = 33 + initial_spent, [initial_spent]
    indices = rng.sample(range(128), 12)
    actions = actions + ((HOLDOUT,) if validate else ())
    for turn, (event, amount) in enumerate(actions):
        if event == 'earn':
            earned += amount
        if event == 'spend':
            purchases.append(amount)
        spent = sum(purchases)
        display = earned - spent
        # A refreshed copy loses its earlier match. Another tracks the entire trace.
        fields = [display, display, display + int(event == 'idle'), 33, 33 - (spent - initial_spent)]
        if not unavailable:
            fields += [earned, 0, *purchases] if collection else [earned, spent]
        if mirror or cache:
            fields += [earned + 100, spent + 100]
        if decoy:
            fields.append(spent - (amount if turn == len(actions)-1 else 0))
        words = [0] * 128
        for index, value in zip(indices, fields):
            words[index] = value
        with Path(directory, f'turn{turn}.bin').open('xb') as out:
            out.write(struct.pack('<128i', *words))
        yield event, amount, display


def check_fixture():
    from tempfile import TemporaryDirectory
    layouts = set()
    for seed, collection, unavailable in ((1, False, False), (2, False, False),
                                          (3, True, False), (4, False, True)):
        with TemporaryDirectory() as directory:
            trace = replay(directory, seed, collection=collection, unavailable=unavailable,
                           validate=True)
            for i, (event, amount, visible) in enumerate(trace):
                assert visible == (33, 23, 8, 8, 42, 37)[i]
                values = struct.unpack('<128i', Path(directory, f'turn{i}.bin').read_bytes())
                if i == 3:
                    assert values.count(8) == 3
                if i == 4:
                    assert (74 in values) == (not unavailable)
                    assert (32 in values) == (not unavailable and not collection)
                    if collection:
                        assert all(x in values for x in (7, 10, 15))
                    layouts.add(values.index(42))
    assert len(layouts) > 1
    with TemporaryDirectory() as directory:
        assert len(list(replay(directory))) == len(ACTIONS)
        assert not Path(directory, 'turn5.bin').exists()
