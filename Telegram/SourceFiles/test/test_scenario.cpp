/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#if defined _DEBUG || defined TDESKTOP_RELEASE_TEST_HARNESS

#include "test/test_runner.h"

namespace Test {

// Per-task overlay slot: an automated test overlay replaces this whole file
// with a scenario using the helper catalog and contracts in test/README.md.
// The repository copy must stay a no-op.
void SetupScenario(not_null<Runner*> runner) {
}

} // namespace Test

#endif // _DEBUG || TDESKTOP_RELEASE_TEST_HARNESS
