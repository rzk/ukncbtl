/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_TAPETESTHOOKS_H_INCLUDED
#define UKNCBTL_EMULATOR_TAPETESTHOOKS_H_INCLUDED

namespace preview_tape::testing
{
void FailRecordingWrites(bool fail);
void FailPlaybackAt(int position);
}

#endif // UKNCBTL_EMULATOR_TAPETESTHOOKS_H_INCLUDED
