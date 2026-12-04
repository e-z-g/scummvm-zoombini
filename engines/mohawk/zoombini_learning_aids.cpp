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

#include "common/system.h"
#include "gui/dialog.h"
#include "gui/gui-manager.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"
#include "gui/widgets/popup.h"

#include "mohawk/zoombini.h"
#include "mohawk/zoombini_learning_aids.h"

namespace Mohawk {

namespace {

const char *const kTraitValueNames[4][5] = {
	{"spiky hair", "a ponytail", "a flat top", "a bald head", "a green cap"},
	{"two eyes", "one eye", "sleepy eyes", "glasses", "sunglasses"},
	{"a green nose", "an orange nose", "a red nose", "a purple nose", "a blue nose"},
	{"sneakers", "roller skates", "a spring", "wheels", "a propeller"},
};

/** "spiky hair, one eye, a red nose and wheels" */
Common::String describeTraits(const ZmbTrait &trait) {
	const byte v[4] = {trait._hair, trait._eyes, trait._nose, trait._feet};
	Common::String s;
	for (int k = 0; k < 4; k++) {
		if (v[k] < 1 || 5 < v[k])
			continue;
		if (!s.empty())
			s += (k == 3) ? " and " : ", ";
		s += kTraitValueNames[k][v[k] - 1];
	}
	return s;
}

const char *bridgeName(bool upper) {
	return upper ? "top" : "bottom";
}

/** Common sizes from the theme, scaled like the rest of the launcher. */
struct Metrics {
	int margin, gap, lineH, rowH, buttonW;
	Metrics() {
		const float scale = g_gui.getScaleFactor();
		margin = MAX(4, static_cast<int>(10 * scale));
		gap = MAX(2, static_cast<int>(4 * scale));
		lineH = g_gui.getFontHeight();
		rowH = MAX(g_gui.xmlEval()->getVar("Globals.Button.Height", 0), lineH + static_cast<int>(6 * scale));
		buttonW = MAX(g_gui.xmlEval()->getVar("Globals.Button.Width", 0), static_cast<int>(80 * scale));
	}
};

void centreInOverlay(int w, int h, int16 &x, int16 &y) {
	const Common::Rect safeArea = g_system->getSafeOverlayArea();
	x = safeArea.left + (safeArea.width() - w) / 2;
	y = safeArea.top + (safeArea.height() - h) / 2;
}

// --- Allergic Cliffs ---

enum {
	kCmdCliffsCheck = 'CLCK',
	kCmdCliffsClear = 'CLCL',
	kCmdCliffsEdit = 'CLED'
};

constexpr uint32 kNoTraitTag = 0xFF;
constexpr int kResultLineCount = 7;

class ZoombiniCliffsDialog : public GUI::Dialog {
public:
	ZoombiniCliffsDialog(ZoombiniCliffsRule &guess, const Common::Array<ZoombiniCliffsSighting> &seen,
						 const Common::Array<bool> &cliffsSendUpper)
		: GUI::Dialog(0, 0, 1, 1), _guess(guess), _seen(seen), _cliffsSendUpper(cliffsSendUpper) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Allergic Cliffs: what is the rule?"), Graphics::kTextAlignCenter);
		_lead = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Zoombinis with"), Graphics::kTextAlignLeft,
										  Common::U32String(), GUI::ThemeEngine::kFontStyleNormal);
		for (int i = 0; i < ZoombiniCliffsRule::kSlotCount; i++) {
			if (0 < i)
				_ors.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("or"), Graphics::kTextAlignRight,
														 Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
			GUI::PopUpWidget *slot = new GUI::PopUpWidget(this, 0, 0, 1, 1, Common::U32String(), kCmdCliffsEdit);
			slot->appendEntry(Common::String("(nothing)"), kNoTraitTag);
			for (int k = 0; k < 4; k++)
				for (int v = 1; v <= 5; v++)
					slot->appendEntry(Common::String(kTraitValueNames[k][v - 1]), k * 5 + v - 1);
			_slots.push_back(slot);
		}
		_crossBy = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("cross by the"), Graphics::kTextAlignLeft,
											 Common::U32String(), GUI::ThemeEngine::kFontStyleNormal);
		_lane = new GUI::PopUpWidget(this, 0, 0, 1, 1, Common::U32String(), kCmdCliffsEdit);
		_lane->appendEntry(Common::String("top"), 1);
		_lane->appendEntry(Common::String("bottom"), 0);
		_tail = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("bridge; every other Zoombini by the other one."),
										  Graphics::kTextAlignLeft, Common::U32String(), GUI::ThemeEngine::kFontStyleNormal);
		for (int i = 0; i < kResultLineCount; i++)
			_results.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignLeft,
														 Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
		_check = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Check"), Common::U32String("Test the rule on the Zoombinis that have met the cliffs"), kCmdCliffsCheck);
		_clear = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Clear"), Common::U32String(), kCmdCliffsClear);
		_close = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Close"), Common::U32String(), GUI::kCloseCmd);
		showGuess();
	}

	void reflowLayout() override {
		const Metrics m;
		const int popupW = g_gui.getStringWidth("an orange nose") + 4 * m.rowH;
		const int orW = g_gui.getStringWidth("or") + m.gap;
		const int leadW = g_gui.getStringWidth("Zoombinis with") + m.gap;
		const int textW = MAX(MAX(leadW + orW + popupW, 3 * m.buttonW + 2 * m.gap),
							  g_gui.getStringWidth("Your rule sends Zoombinis like this one to the bottom bridge,"));
		_w = 2 * m.margin + textW;
		const int slotsH = ZoombiniCliffsRule::kSlotCount * (m.rowH + m.gap);
		_h = 2 * m.margin + m.lineH + 2 * m.gap + slotsH + m.rowH + m.gap + m.lineH + 3 * m.gap + kResultLineCount * m.lineH + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);

		int y = m.margin;
		_title->setPos(m.margin, y);
		_title->setSize(textW, m.lineH);
		y += m.lineH + 2 * m.gap;
		const int textOffset = (m.rowH - m.lineH) / 2;
		_lead->setPos(m.margin, y + textOffset);
		_lead->setSize(leadW, m.lineH);
		for (int i = 0; i < ZoombiniCliffsRule::kSlotCount; i++) {
			if (0 < i) {
				_ors[i - 1]->setPos(m.margin + leadW, y + textOffset);
				_ors[i - 1]->setSize(orW - m.gap, m.lineH);
			}
			_slots[i]->setPos(m.margin + leadW + orW, y);
			_slots[i]->setSize(popupW, m.rowH);
			y += m.rowH + m.gap;
		}
		const int crossW = g_gui.getStringWidth("cross by the") + m.gap;
		const int laneW = g_gui.getStringWidth("bottom") + 3 * m.rowH;
		_crossBy->setPos(m.margin, y + textOffset);
		_crossBy->setSize(crossW, m.lineH);
		_lane->setPos(m.margin + crossW, y);
		_lane->setSize(laneW, m.rowH);
		y += m.rowH + m.gap;
		_tail->setPos(m.margin, y);
		_tail->setSize(textW, m.lineH);
		y += m.lineH + 3 * m.gap;
		for (GUI::StaticTextWidget *line : _results) {
			line->setPos(m.margin, y);
			line->setSize(textW, m.lineH);
			y += m.lineH;
		}
		const int footerY = _h - m.margin - m.rowH;
		_check->setPos(m.margin, footerY);
		_check->setSize(m.buttonW, m.rowH);
		_clear->setPos(m.margin + m.buttonW + m.gap, footerY);
		_clear->setSize(m.buttonW, m.rowH);
		_close->setPos(_w - m.margin - m.buttonW, footerY);
		_close->setSize(m.buttonW, m.rowH);
		GUI::Dialog::reflowLayout();
	}

	void handleCommand(GUI::CommandSender *sender, uint32 cmd, uint32 data) override {
		switch (cmd) {
		case kCmdCliffsEdit:
			readGuess();
			// A verdict on the old rule would be misleading next to the new one.
			setResults(Common::Array<Common::String>());
			break;
		case kCmdCliffsClear:
			_guess.clear();
			showGuess();
			setResults(Common::Array<Common::String>());
			break;
		case kCmdCliffsCheck:
			readGuess();
			setResults(check());
			break;
		default:
			GUI::Dialog::handleCommand(sender, cmd, data);
			break;
		}
	}

private:
	void showGuess() {
		for (int i = 0; i < ZoombiniCliffsRule::kSlotCount; i++) {
			const int8 kind = _guess._kinds[i];
			_slots[i]->setSelectedTag(kind < 0 ? kNoTraitTag : kind * 5 + _guess._values[i] - 1);
		}
		_lane->setSelectedTag(_guess._listedGoUpper ? 1 : 0);
	}

	void readGuess() {
		for (int i = 0; i < ZoombiniCliffsRule::kSlotCount; i++) {
			const uint32 tag = _slots[i]->getSelectedTag();
			if (tag < 20) {
				_guess._kinds[i] = static_cast<int8>(tag / 5);
				_guess._values[i] = static_cast<byte>(tag % 5 + 1);
			} else {
				_guess._kinds[i] = -1;
				_guess._values[i] = 0;
			}
		}
		_guess._listedGoUpper = _lane->getSelectedTag() == 1;
	}

	void setResults(const Common::Array<Common::String> &lines) {
		for (uint i = 0; i < _results.size(); i++)
			_results[i]->setLabel(Common::U32String(i < lines.size() ? lines[i] : Common::String()));
		g_gui.scheduleTopDialogRedraw();
	}

	/**
	 * The verdict. It speaks only of Zoombinis the player has watched the
	 * cliffs judge, so it is never a way to ask the cliffs about a Zoombini
	 * before sending it; the comparison with every possible Zoombini waits
	 * until there is nobody left to send.
	 */
	Common::Array<Common::String> check() const {
		Common::Array<Common::String> lines;
		if (_guess.isEmpty()) {
			lines.push_back("Choose at least one trait first.");
			return lines;
		}
		if (_seen.empty()) {
			lines.push_back("No Zoombini has met the cliffs yet.");
			lines.push_back("Send a few across, then check the rule against them.");
			return lines;
		}

		Common::Array<const ZoombiniCliffsSighting *> misses;
		for (const ZoombiniCliffsSighting &s : _seen) {
			if (_guess.sendsUpper(s._trait) != s._belongsUpper)
				misses.push_back(&s);
		}
		const uint agree = _seen.size() - misses.size();
		if (misses.empty()) {
			lines.push_back(Common::String::format("Your rule fits all %u Zoombinis that have met the cliffs.", _seen.size()));
		} else {
			lines.push_back(Common::String::format("Your rule fits %u of the %u Zoombinis that have met the cliffs.", agree, _seen.size()));
			const uint shown = MIN<uint>(misses.size(), kResultLineCount - 2);
			for (uint i = 0; i < shown; i++) {
				const ZoombiniCliffsSighting &s = *misses[i];
				Common::String who = s._name.encode();
				if (who.empty())
					who = "A Zoombini";
				lines.push_back(Common::String::format("%s (%s) belongs on the %s bridge.", who.c_str(),
													   describeTraits(s._trait).c_str(), bridgeName(s._belongsUpper)));
			}
			if (shown < misses.size())
				lines.push_back(Common::String::format("... and %u more.", misses.size() - shown));
			return lines;
		}

		if (_cliffsSendUpper.size() != ZmbTrait::SNOID_MAX) {
			lines.push_back("The cliffs might still surprise you: keep testing it on the others.");
			return lines;
		}
		// Nobody is left to cross, so now say whether the rule is the cliffs' own.
		for (int idx = 0; idx < ZmbTrait::SNOID_MAX; idx++) {
			const ZmbTrait trait = zoombiniTraitFromIndex(idx);
			if (_guess.sendsUpper(trait) == _cliffsSendUpper[idx])
				continue;
			lines.push_back("It isn't quite the cliffs' rule, though. A Zoombini not in this group,");
			lines.push_back(Common::String::format("with %s,", describeTraits(trait).c_str()));
			lines.push_back(Common::String::format("would belong on the %s bridge; your rule sends it to the %s.",
												   bridgeName(_cliffsSendUpper[idx]), bridgeName(!_cliffsSendUpper[idx])));
			return lines;
		}
		lines.push_back("It is the cliffs' rule exactly: it would sort any Zoombini the way they do.");
		return lines;
	}

	ZoombiniCliffsRule &_guess;
	const Common::Array<ZoombiniCliffsSighting> &_seen;
	const Common::Array<bool> &_cliffsSendUpper;
	GUI::StaticTextWidget *_title;
	GUI::StaticTextWidget *_lead;
	Common::Array<GUI::StaticTextWidget *> _ors;
	Common::Array<GUI::PopUpWidget *> _slots;
	GUI::StaticTextWidget *_crossBy;
	GUI::PopUpWidget *_lane;
	GUI::StaticTextWidget *_tail;
	Common::Array<GUI::StaticTextWidget *> _results;
	GUI::ButtonWidget *_check;
	GUI::ButtonWidget *_clear;
	GUI::ButtonWidget *_close;
};

// --- Pizza Pass ---

enum {
	kCmdPizzaMark = 'PZ00', // + troll * kToppingCount + topping
	kCmdPizzaClear = 'PZCL'
};

const char *const kTrollNames[ZoombiniPizzaNotes::kTrollCount] = {"Arno", "Willa", "Shyler"};
const char *const kToppingNames[ZoombiniPizzaNotes::kToppingCount] = {
	"Olives", "Green peppers", "Pepperoni", "Mushrooms", "Cheese", "Cherry", "Whipped cream", "Chocolate sauce"};
const char *const kMarkLabels[3] = {"", "Yes", "No"};

class ZoombiniPizzaDialog : public GUI::Dialog {
public:
	ZoombiniPizzaDialog(ZoombiniPizzaNotes &notes, int trollCount, const Common::Array<int> &toppings)
		: GUI::Dialog(0, 0, 1, 1), _notes(notes), _trollCount(trollCount), _toppings(toppings) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Pizza Pass: what does each troll want?"), Graphics::kTextAlignCenter);
		_hint = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Click a box to mark Yes, then No, then blank again."),
										  Graphics::kTextAlignCenter, Common::U32String(), GUI::ThemeEngine::kFontStyleNormal);
		for (int t = 0; t < _trollCount; t++)
			_trollLabels.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(kTrollNames[t]), Graphics::kTextAlignCenter));
		for (int topping : _toppings) {
			_toppingLabels.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(kToppingNames[topping]), Graphics::kTextAlignLeft,
															   Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
			for (int t = 0; t < _trollCount; t++)
				_cells.push_back(new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String(kMarkLabels[_notes._marks[t][topping]]),
													   Common::U32String(), kCmdPizzaMark + t * ZoombiniPizzaNotes::kToppingCount + topping));
		}
		_clear = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Clear"), Common::U32String(), kCmdPizzaClear);
		_close = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Close"), Common::U32String(), GUI::kCloseCmd);
	}

	void reflowLayout() override {
		const Metrics m;
		const int labelW = g_gui.getStringWidth("Chocolate sauce") + 2 * m.gap;
		const int cellW = MAX(g_gui.getStringWidth("Shyler"), g_gui.getStringWidth("Yes")) + 4 * m.gap + m.rowH;
		const int gridW = labelW + _trollCount * (cellW + m.gap);
		const int innerW = MAX(MAX(gridW, 2 * m.buttonW + 2 * m.gap), g_gui.getStringWidth("Click a box to mark Yes, then No, then blank again."));
		_w = 2 * m.margin + innerW;
		_h = 2 * m.margin + 2 * m.lineH + 3 * m.gap + m.lineH + m.gap + _toppings.size() * (m.rowH + m.gap) + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);

		int y = m.margin;
		_title->setPos(m.margin, y);
		_title->setSize(innerW, m.lineH);
		y += m.lineH + m.gap;
		_hint->setPos(m.margin, y);
		_hint->setSize(innerW, m.lineH);
		y += m.lineH + 2 * m.gap;
		const int gridX = m.margin + (innerW - gridW) / 2;
		for (int t = 0; t < _trollCount; t++) {
			_trollLabels[t]->setPos(gridX + labelW + t * (cellW + m.gap), y);
			_trollLabels[t]->setSize(cellW, m.lineH);
		}
		y += m.lineH + m.gap;
		const int textOffset = (m.rowH - m.lineH) / 2;
		for (uint row = 0; row < _toppings.size(); row++) {
			_toppingLabels[row]->setPos(gridX, y + textOffset);
			_toppingLabels[row]->setSize(labelW, m.lineH);
			for (int t = 0; t < _trollCount; t++) {
				GUI::ButtonWidget *cell = _cells[row * _trollCount + t];
				cell->setPos(gridX + labelW + t * (cellW + m.gap), y);
				cell->setSize(cellW, m.rowH);
			}
			y += m.rowH + m.gap;
		}
		const int footerY = _h - m.margin - m.rowH;
		_clear->setPos(m.margin, footerY);
		_clear->setSize(m.buttonW, m.rowH);
		_close->setPos(_w - m.margin - m.buttonW, footerY);
		_close->setSize(m.buttonW, m.rowH);
		GUI::Dialog::reflowLayout();
	}

	void handleCommand(GUI::CommandSender *sender, uint32 cmd, uint32 data) override {
		const uint32 cellCount = ZoombiniPizzaNotes::kTrollCount * ZoombiniPizzaNotes::kToppingCount;
		if (kCmdPizzaMark <= cmd && cmd < kCmdPizzaMark + cellCount) {
			const int troll = (cmd - kCmdPizzaMark) / ZoombiniPizzaNotes::kToppingCount;
			const int topping = (cmd - kCmdPizzaMark) % ZoombiniPizzaNotes::kToppingCount;
			byte &mark = _notes._marks[troll][topping];
			mark = (mark + 1) % 3;
			refreshCells();
		} else if (cmd == kCmdPizzaClear) {
			_notes.clear();
			refreshCells();
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	void refreshCells() {
		for (uint row = 0; row < _toppings.size(); row++)
			for (int t = 0; t < _trollCount; t++)
				_cells[row * _trollCount + t]->setLabel(Common::U32String(kMarkLabels[_notes._marks[t][_toppings[row]]]));
		g_gui.scheduleTopDialogRedraw();
	}

	ZoombiniPizzaNotes &_notes;
	const int _trollCount;
	const Common::Array<int> &_toppings;
	GUI::StaticTextWidget *_title;
	GUI::StaticTextWidget *_hint;
	Common::Array<GUI::StaticTextWidget *> _trollLabels;
	Common::Array<GUI::StaticTextWidget *> _toppingLabels;
	Common::Array<GUI::ButtonWidget *> _cells;
	GUI::ButtonWidget *_clear;
	GUI::ButtonWidget *_close;
};

} // End of anonymous namespace

void ZoombiniCliffsRule::clear() {
	for (int i = 0; i < kSlotCount; i++) {
		_kinds[i] = -1;
		_values[i] = 0;
	}
	_listedGoUpper = true;
}

bool ZoombiniCliffsRule::isEmpty() const {
	for (int i = 0; i < kSlotCount; i++) {
		if (0 <= _kinds[i])
			return false;
	}
	return true;
}

bool ZoombiniCliffsRule::sendsUpper(const ZmbTrait &trait) const {
	bool listed = false;
	for (int i = 0; i < kSlotCount && !listed; i++) {
		if (0 <= _kinds[i] && _kinds[i] < 4)
			listed = trait.getTraitValue(ZmbTrait::traitKindFromIndex(_kinds[i])) == _values[i];
	}
	return listed == _listedGoUpper;
}

int zoombiniTraitIndex(const ZmbTrait &trait) {
	return (((trait._hair - 1) * 5 + trait._eyes - 1) * 5 + trait._nose - 1) * 5 + trait._feet - 1;
}

ZmbTrait zoombiniTraitFromIndex(int idx) {
	ZmbTrait trait;
	trait._feet = idx % 5 + 1;
	trait._nose = idx / 5 % 5 + 1;
	trait._eyes = idx / 25 % 5 + 1;
	trait._hair = idx / 125 + 1;
	return trait;
}

void runCliffsRuleDialog(MohawkEngine_Zoombini *vm, ZoombiniCliffsRule &guess,
						 const Common::Array<ZoombiniCliffsSighting> &seen,
						 const Common::Array<bool> &cliffsSendUpper) {
	ZoombiniCliffsDialog dialog(guess, seen, cliffsSendUpper);
	PauseToken pause = vm->pauseEngine();
	dialog.runModal();
}

void ZoombiniPizzaNotes::clear() {
	for (int t = 0; t < kTrollCount; t++)
		for (int i = 0; i < kToppingCount; i++)
			_marks[t][i] = kBlank;
}

void runPizzaNotesDialog(MohawkEngine_Zoombini *vm, ZoombiniPizzaNotes &notes, int trollCount,
						 const Common::Array<int> &toppings) {
	ZoombiniPizzaDialog dialog(notes, CLIP(trollCount, 1, static_cast<int>(ZoombiniPizzaNotes::kTrollCount)), toppings);
	PauseToken pause = vm->pauseEngine();
	dialog.runModal();
}

} // End of namespace Mohawk
