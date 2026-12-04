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

/**
 * A rule of the Allergic Cliffs' kind: Zoombinis with any listed trait (or,
 * with @ref _allRequired, every listed trait) take one bridge, the rest the
 * other. The cliffs themselves only ever use "any"; "every" is there so the
 * tool does not give that away.
 */
struct ZoombiniCliffsRule {
	static constexpr int kSlotCount = 5;
	/** Trait kind of each slot (ZmbTrait::TraitKind), or -1 for an empty slot. */
	int8 _kinds[kSlotCount];
	byte _values[kSlotCount];
	/** Whether Zoombinis with a listed trait take the top bridge. */
	bool _listedGoUpper = true;
	/** Whether a Zoombini needs every listed trait (AND) rather than any one (OR). */
	bool _allRequired = false;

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

/** The player's marks in the Pizza Pass table, and the orders the player has written. */
struct ZoombiniPizzaNotes {
	enum Mark : byte {
		kBlank = 0,
		kYes = 1,
		kNo = 2
	};
	static constexpr int kTrollCount = 3;
	static constexpr int kToppingCount = 8;
	byte _marks[kTrollCount][kToppingCount];
	/** Each troll's order as the player wrote it: bit i for topping i. */
	byte _orders[kTrollCount];

	ZoombiniPizzaNotes() { clear(); }
	void clear();
	void clearMarks();
	void clearOrders();
};

/** A meal the player has watched a troll taste. */
struct ZoombiniPizzaTasting {
	/** What the troll did, as the player sees it. */
	enum Reaction : byte {
		/** Threw it away: it has a topping the troll does not want. */
		kThrown = 0,
		/** Asked for more: every topping is wanted, but some are missing. */
		kMore = 1,
		/** Ate it: exactly the order. */
		kEaten = 2
	};
	byte _troll;
	/** Bit i for topping i. */
	byte _meal;
	Reaction _reaction;

	/** What a troll with @p order would do with @p meal. */
	static Reaction react(byte order, byte meal);
};

/**
 * Let the player mark @p notes and write each troll's order. @p trollCount
 * trolls (Arno, Willa, Shyler, in that order) are at the table; @p toppings
 * lists the topping indices this level's machine offers, in
 * ZoombiniPuzzlePizza::ToppingKind order; a written order is checked only
 * against @p tastings.
 */
void runPizzaNotesDialog(MohawkEngine_Zoombini *vm, ZoombiniPizzaNotes &notes, int trollCount,
						 const Common::Array<int> &toppings, const Common::Array<ZoombiniPizzaTasting> &tastings);

/**
 * The player's key to the Mudball Wall: which of the machine's settings
 * (0 drop colour, 1 shape, 2 colour, as the machine numbers its button rows)
 * the rows, columns and, from level 3, the spots inside a square go by, and
 * which value heads each one. The shift says the column headings belong to the
 * top row and each row down moves them right, or that the row headings
 * belong to the first spot and each spot across moves them down; that is how
 * levels 2 and 4 build their walls. Every option is offered at every level,
 * so the tool does not say which level does what.
 */
struct ZoombiniMudballKey {
	enum Axis {
		kRows = 0,
		kColumns = 1,
		kSpots = 2,
		kAxisCount = 3
	};
	enum Shift : byte {
		kNoShift = 0,
		/** Each row down, the columns move right. */
		kColumnsPerRow = 1,
		/** Each spot across, the rows move down. */
		kRowsPerSpot = 2
	};
	int8 _setting[kAxisCount];
	int8 _headers[kAxisCount][5];
	Shift _shift = kNoShift;
	byte _shiftAmount = 1;

	ZoombiniMudballKey() { clear(); }
	void clear();
	/**
	 * Where the key sends a mudball with machine settings @p values: the
	 * wall's slot index (row * 5 + column, or row * 25 + column * 5 + spot
	 * with spots), or -1 if the key does not yet say.
	 */
	int predict(const int16 values[3], bool spots) const;
};

/** A mudball the player has fired, and the wall slot it hit. */
struct ZoombiniMudballShot {
	int16 _values[3];
	int16 _slot;
};

/** Let the player edit @p key, checked only against @p shots; @p spots is true from level 3. */
void runMudballKeyDialog(MohawkEngine_Zoombini *vm, ZoombiniMudballKey &key, bool spots,
						 const Common::Array<ZoombiniMudballShot> &shots);

} // End of namespace Mohawk

#endif
