/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */


#ifndef MOHAWK_ZOOMBINI_FLASHLIGHT_H
#define MOHAWK_ZOOMBINI_FLASHLIGHT_H

#include "common/scummsys.h"

namespace Mohawk {

class MohawkEngine_Zoombini;
struct ZmbTrait;

/**
 * (ScummVM addition) The flashlight: a learning aid that makes every Zoombini
 * with one chosen trait value glow, on any page. It shows only what is already
 * on screen, so it changes no puzzle. After TERC's INFACT "Flashlight Tool"
 * (Asbell-Clarke et al., Frontiers in Education 9, 2024).
 */
class ZoombiniFlashlight {
public:
	/** Whether a value is chosen. */
	bool isOn() const { return 0 <= _kind; }
	/** Whether a Zoombini with @p trait has the chosen value. */
	bool matches(const ZmbTrait &trait) const;
	/** Choose @p value (1-5) of trait kind @p kind (ZmbTrait::TraitKind), or -1 for none. */
	void set(int8 kind, byte value);
	int8 getKind() const { return _kind; }
	byte getValue() const { return _value; }

	/**
	 * Show the picker over the game and apply the choice.
	 * @return Whether the choice changed.
	 */
	bool runPicker(MohawkEngine_Zoombini *vm);

private:
	int8 _kind = -1;
	byte _value = 0;
};

} // End of namespace Mohawk

#endif
