"""callcheck.py's reading of our source: the calls a body makes, with our
own helpers looked into, catch blocks' rethrows, variables made with
parentheses and member calls told apart, and the loop tests the compiler
repeats found. The Newton Press bug (2026-12-15) is the case it is for: our
CorrectAnyBadStyleRuns threw in two places where the ROM throws in one.
Needs no ROM.

    python tools/newton-rom/tests/test_callcheck.py
"""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'analysis'))
import callcheck

KNOWN = {'Throw', 'RunsDelete', 'RunsInsert', 'ObjectFlags', 'TotalRunLength',
         'Length', 'Done', 'Next', 'Close', 'GetFrameSlot'}

SOURCE = '''
static void
ThrowStyles(long err)
{
	Throw((ExceptionName) "evt.ex", (void*) err, nil);
}


// ROM 0x0017a8fc CorrectAnyBadStyleRuns__F6RefVarl
// Before the 2026-12-15 fix: two throws where the ROM has one.
void
CorrectAnyBadStyleRuns(RefArg styles, long textLength)
{
	long total = TotalRunLength(styles);    // Throw(x) in a comment
	if (total >= textLength)
	{
		if (ObjectFlags(styles) & kObjReadOnly)
			ThrowStyles(-8009);
		RunsDelete(styles, textLength, total - textLength);
		return;
	}
	if (ObjectFlags(styles) & kObjReadOnly)
		Throw((ExceptionName) "evt.ex(", (void*) -8009, nil);
	RunsInsert(styles, total, textLength - total);
}


// ROM 0x00001000 Walk
void
Walk(TIter& iter)
{
	RefVar Length(GetFrameSlotRef(x, RSSYMlength));
	for ( ; !iter.Done(); iter.Next())
		iter.Close();
	newton_catch_all
	{
		Throw(name, data, destructor);
	}
}
'''


class TestCallCheck(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        os.makedirs(os.path.join(cls.tmp.name, 'views'))
        cls.path = os.path.join(cls.tmp.name, 'views', 'StyleRuns.cpp')
        with open(cls.path, 'w') as f:
            f.write(SOURCE)
        cls.bodies = {b[3]: b for b in callcheck.our_bodies(cls.tmp.name)}
        cls.helpers = callcheck.our_helpers(cls.tmp.name)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def calls(self, mangled):
        path, _, _, _, _, body = self.bodies[mangled]
        body = callcheck.expand(body, path, KNOWN, self.helpers)
        return callcheck.our_calls(body, KNOWN)

    def test_bodies(self):
        self.assertEqual(set(self.bodies), {'CorrectAnyBadStyleRuns__F6RefVarl', 'Walk'})
        path, line, addr, _, ours, _ = self.bodies['CorrectAnyBadStyleRuns__F6RefVarl']
        self.assertEqual((addr, ours), (0x0017a8fc, 'CorrectAnyBadStyleRuns'))

    def test_helper_looked_into(self):
        calls, member, looped = self.calls('CorrectAnyBadStyleRuns__F6RefVarl')
        # one Throw written, one inside ThrowStyles; the comment and the
        # string's parenthesis do not count
        self.assertEqual(calls['Throw'], 2)
        self.assertEqual(calls['ObjectFlags'], 2)
        self.assertEqual(calls['TotalRunLength'], 1)

    def test_rethrow_member_loop_variable(self):
        calls, member, looped = self.calls('Walk')
        self.assertEqual(calls['Throw'], 0)            # a catch passing it on
        self.assertEqual(calls['Length'], 0)           # `RefVar Length(...)` is a variable
        self.assertEqual(calls['GetFrameSlot'], 1)     # GetFrameSlotRef, aliased
        self.assertEqual((calls['Done'], member['Done'], looped['Done']), (1, 1, 1))
        self.assertEqual((calls['Next'], looped['Next']), (1, 0))  # the step, not the test
        self.assertEqual(member['Close'], 1)

    def test_unnamed_starts(self):
        # mov ip, sp / push {..., fp, ip, lr, pc}; the same move with no
        # push after it is not a function's start
        rom = bytes.fromhex('e1a00000' 'e1a0c00d' 'e92dd830' 'e24cb004' 'e1a0c00d' 'e1a00000')
        self.assertEqual(callcheck.unnamed_starts(rom, len(rom)), {4})


if __name__ == '__main__':
    unittest.main()
