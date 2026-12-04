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

#ifndef MOHAWK_ZOOMBINI_LEARNING_AIDS_H
#define MOHAWK_ZOOMBINI_LEARNING_AIDS_H

#include "common/array.h"
#include "common/ustr.h"
#include "mohawk/zoombini_state.h"

namespace Mohawk {

class MohawkEngine_Zoombini;

/**
 * Two note-taking aids that are not in the original game, after the tools in
 * TERC's INFACT curriculum: a rule the player writes for the Allergic Cliffs
 * and checks against the Zoombinis seen so far, and a Yes/No table of what
 * each Pizza Pass troll likes. Both open on F3 in their puzzle. Neither tells
 * the player anything the game has not already shown them.
 */

/** A rule of the Allergic Cliffs' kind: Zoombinis with any listed trait take one bridge, the rest the other. */
struct ZoombiniCliffsRule {
	static constexpr int kSlotCount = 5;
	/** Trait kind of each slot (ZmbTrait::TraitKind), or -1 for an empty slot. */
	int8 _kinds[kSlotCount];
	byte _values[kSlotCount];
	/** Whether Zoombinis with a listed trait take the top bridge. */
	bool _listedGoUpper = true;

	ZoombiniCliffsRule() { clear(); }
	void clear();
	bool isEmpty() const;
	/** The bridge this rule sends a Zoombini to: true for the top one. */
	bool sendsUpper(const ZmbTrait &trait) const;
};

/** A Zoombini the player has watched the cliffs judge. */
struct ZoombiniCliffsSighting {
	Common::U32String _name;
	ZmbTrait _trait;
	/** The bridge the cliffs showed this Zoombini belongs on: true for the top one. */
	bool _belongsUpper;
};

/**
 * Let the player edit @p guess and check it against @p seen.
 * @p cliffsSendUpper, indexed by trait (see zoombiniTraitIndex()), is the
 * cliffs' own rule; it is empty until no Zoombini is left to cross, and only
 * then may the dialog compare the guess with Zoombinis the player has not seen.
 */
void runCliffsRuleDialog(MohawkEngine_Zoombini *vm, ZoombiniCliffsRule &guess,
						 const Common::Array<ZoombiniCliffsSighting> &seen,
						 const Common::Array<bool> &cliffsSendUpper);

/** 0-624 for a complete trait set. */
int zoombiniTraitIndex(const ZmbTrait &trait);
/** The trait set with index @p idx. */
ZmbTrait zoombiniTraitFromIndex(int idx);

/** The player's marks in the Pizza Pass table. */
struct ZoombiniPizzaNotes {
	enum Mark : byte {
		kBlank = 0,
		kYes = 1,
		kNo = 2
	};
	static constexpr int kTrollCount = 3;
	static constexpr int kToppingCount = 8;
	byte _marks[kTrollCount][kToppingCount];

	ZoombiniPizzaNotes() { clear(); }
	void clear();
};

/**
 * Let the player mark @p notes. @p trollCount trolls (Arno, Willa, Shyler, in
 * that order) are at the table; @p toppings lists the topping indices this
 * level's machine offers, in ZoombiniPuzzlePizza::ToppingKind order.
 */
void runPizzaNotesDialog(MohawkEngine_Zoombini *vm, ZoombiniPizzaNotes &notes, int trollCount,
						 const Common::Array<int> &toppings);

} // End of namespace Mohawk

#endif
