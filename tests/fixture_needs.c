/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
int fixture_two_answer(void);

#if defined(_WIN32)
__declspec(dllexport)
#endif
int fixture_answer(void)
{
    return (fixture_two_answer() + 35);
}
