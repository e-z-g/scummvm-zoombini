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
#include "graphics/paletteman.h"
#include "graphics/surface.h"
#include "gui/dialog.h"
#include "gui/gui-manager.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"
#include "gui/widgets/popup.h"

#include "mohawk/bitmap.h"
#include "mohawk/resource.h"
#include "mohawk/zoombini.h"
#include "mohawk/zoombini_graphics.h"
#include "mohawk/zoombini_learning_aids.h"
#include "mohawk/zoombini_resource.h"

namespace Mohawk {

namespace {

// --- Pictures from the game ---

/**
 * An RGBA copy of @p area of @p src, sized @p w x @p h. Palette index 0 is
 * the game's transparent colour, so with @p clearZero it becomes clear and the
 * dialog shows through the corners of a sprite.
 */
Graphics::Surface *toRgba(const Graphics::Surface &src, Common::Rect area, const byte *palette, bool clearZero, int w, int h) {
	area.clip(Common::Rect(src.w, src.h));
	if (area.isEmpty())
		return nullptr;
	const Graphics::PixelFormat rgba = Graphics::PixelFormat::createFormatRGBA32();
	Graphics::Surface full;
	full.create(area.width(), area.height(), rgba);
	for (int y = 0; y < area.height(); y++) {
		for (int x = 0; x < area.width(); x++) {
			const uint32 pixel = src.getPixel(area.left + x, area.top + y);
			uint8 r, g, b;
			if (src.format.isCLUT8()) {
				if (clearZero && pixel == 0) {
					full.setPixel(x, y, rgba.ARGBToColor(0, 0, 0, 0));
					continue;
				}
				r = palette[3 * pixel];
				g = palette[3 * pixel + 1];
				b = palette[3 * pixel + 2];
			} else {
				src.format.colorToRGB(pixel, r, g, b);
			}
			full.setPixel(x, y, rgba.ARGBToColor(255, r, g, b));
		}
	}
	if (w == full.w && h == full.h) {
		Graphics::Surface *copy = new Graphics::Surface();
		copy->copyFrom(full);
		full.free();
		return copy;
	}
	Graphics::Surface *scaled = full.scale(w, h, true);
	full.free();
	return scaled;
}

void freeSurface(Graphics::Surface *&surface) {
	if (surface) {
		surface->free();
		delete surface;
		surface = nullptr;
	}
}

/** Decode a compound tBMP; the frames are the caller's to delete. */
Common::Array<MohawkSurface *> decodeFrames(Common::SeekableReadStream *stream) {
	Common::Array<MohawkSurface *> frames;
	if (!stream)
		return frames;
	MohawkBitmap decoder;
	return decoder.decodeImages(stream);
}

/** One frame of one of the current page's tBMPs, at @p scale of its size. */
Graphics::Surface *pageFrame(MohawkEngine_Zoombini *vm, uint16 bitmapId, uint frame, const byte *palette, float scale) {
	Common::Array<MohawkSurface *> frames = decodeFrames(vm->getResource(ID_TBMP, ZmbResource(ZmbResource::kPage, bitmapId)));
	Graphics::Surface *result = nullptr;
	if (frame < frames.size()) {
		const Graphics::Surface *s = frames[frame]->getSurface();
		result = toRgba(*s, Common::Rect(s->w, s->h), palette, true,
						MAX(1, static_cast<int>(s->w * scale)), MAX(1, static_cast<int>(s->h * scale)));
	}
	for (MohawkSurface *f : frames)
		delete f;
	return result;
}

void grabGamePalette(byte palette[3 * 256]) {
	g_system->getPaletteManager()->grabPalette(palette, 0, 256);
}

// The Zoombini maker's trait buttons: PICKER.MHK tBMP 4400 holds, for each
// kind in trait order and each value 1-5, a plain icon and then a selected one.
constexpr uint16 kPickerIconsId = 4400;
constexpr uint16 kPickerPaletteId = 4000;
constexpr int kPickerIconCount = 40;

/** The 40 trait icons; empty if the archive is missing. */
Common::Array<Graphics::Surface *> loadTraitIcons(MohawkEngine_Zoombini *vm) {
	Common::Array<Graphics::Surface *> icons;
	MohawkArchive archive;
	if (!archive.openFile(Common::Path(vm->getArchiveRoot()).append(ZMB_MHK_PICKER)))
		return icons;

	// Entries the picker's palette does not set are the ones shared by every page.
	byte palette[3 * 256];
	grabGamePalette(palette);
	Common::SeekableReadStream *shpl = archive.getResource(ID_SHPL, kPickerPaletteId);
	if (shpl) {
		shpl->skip(4);
		const uint16 start = shpl->readUint16BE();
		const uint16 count = shpl->readUint16BE();
		for (uint i = start; i < MIN<uint>(256, start + count) && !shpl->eos(); i++) {
			shpl->read(palette + 3 * i, 3);
			shpl->skip(1);
		}
		delete shpl;
	}

	Common::Array<MohawkSurface *> frames = decodeFrames(archive.getResource(ID_TBMP, kPickerIconsId));
	if (frames.size() == kPickerIconCount) {
		for (MohawkSurface *frame : frames) {
			const Graphics::Surface *s = frame->getSurface();
			icons.push_back(toRgba(*s, Common::Rect(s->w, s->h), palette, false, s->w, s->h));
		}
	}
	for (MohawkSurface *frame : frames)
		delete frame;
	return icons;
}

void freeSurfaces(Common::Array<Graphics::Surface *> &surfaces) {
	for (Graphics::Surface *&s : surfaces)
		freeSurface(s);
	surfaces.clear();
}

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

/** Common sizes from the theme. */
struct Metrics {
	float scale;
	int margin, gap, lineH, rowH, buttonW;
	Metrics() {
		scale = g_gui.getScaleFactor();
		margin = MAX(4, static_cast<int>(10 * scale));
		gap = MAX(2, static_cast<int>(4 * scale));
		lineH = g_gui.getFontHeight();
		rowH = MAX(g_gui.xmlEval()->getVar("Globals.Button.Height", 0), lineH + static_cast<int>(6 * scale));
		buttonW = MAX(g_gui.xmlEval()->getVar("Globals.Button.Width", 0), static_cast<int>(80 * scale));
	}
	int px(int n) const { return static_cast<int>(n * scale); }
};

void centreInOverlay(int w, int h, int16 &x, int16 &y) {
	const Common::Rect safeArea = g_system->getSafeOverlayArea();
	x = safeArea.left + (safeArea.width() - w) / 2;
	y = safeArea.top + (safeArea.height() - h) / 2;
}

// --- Choosing one trait ---

enum {
	kCmdPickTrait = 'TP00', // + kind * 5 + value - 1
	kCmdRemoveTrait = 'TPRM'
};

/** The 4x5 grid of trait icons; closes with the choice. */
class ZoombiniTraitPickDialog : public GUI::Dialog {
public:
	static constexpr int kCancelled = -2;
	static constexpr int kRemoved = -1;

	ZoombiniTraitPickDialog(const Common::Array<Graphics::Surface *> &icons, int current)
		: GUI::Dialog(0, 0, 1, 1), _icons(icons), _current(current) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Choose a trait"), Graphics::kTextAlignCenter);
		for (int k = 0; k < 4; k++)
			for (int v = 1; v <= 5; v++)
				_buttons.push_back(new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String(kTraitValueNames[k][v - 1]), kCmdPickTrait + k * 5 + v - 1));
		_remove = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Remove"), Common::U32String(), kCmdRemoveTrait);
		_cancel = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Cancel"), Common::U32String(), GUI::kCloseCmd);
		_remove->setEnabled(0 <= current);
	}

	int getResult() const { return _result; }

	void open() override {
		GUI::Dialog::open();
		// A button keeps an image only while its dialog is visible.
		for (uint idx = 0; idx < _buttons.size(); idx++) {
			const bool chosen = static_cast<int>(idx) == _current;
			_buttons[idx]->setGfx(_icons[2 * idx + (chosen ? 1 : 0)], GUI::kPicButtonStateEnabled, true);
			_buttons[idx]->setGfx(_icons[2 * idx + 1], GUI::kPicButtonHighlight, true);
			_buttons[idx]->setGfx(_icons[2 * idx + 1], GUI::kPicButtonStatePressed, true);
		}
	}

	void reflowLayout() override {
		const Metrics m;
		const int iconW = m.px(_icons[0]->w), iconH = m.px(_icons[0]->h);
		const int gap = MAX(2, m.px(6));
		const int gridW = 5 * iconW + 4 * gap;
		_w = 2 * m.margin + gridW;
		_h = 2 * m.margin + m.lineH + gap + 4 * iconH + 3 * gap + 2 * gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);
		_title->setPos(m.margin, m.margin);
		_title->setSize(gridW, m.lineH);
		const int gridY = m.margin + m.lineH + gap;
		for (uint i = 0; i < _buttons.size(); i++) {
			_buttons[i]->setPos(m.margin + (i % 5) * (iconW + gap), gridY + (i / 5) * (iconH + gap));
			_buttons[i]->setSize(iconW, iconH);
		}
		const int footerY = _h - m.margin - m.rowH;
		_remove->setPos(m.margin, footerY);
		_remove->setSize(m.buttonW, m.rowH);
		_cancel->setPos(_w - m.margin - m.buttonW, footerY);
		_cancel->setSize(m.buttonW, m.rowH);
		GUI::Dialog::reflowLayout();
	}

	void handleCommand(GUI::CommandSender *sender, uint32 cmd, uint32 data) override {
		if (kCmdPickTrait <= cmd && cmd < kCmdPickTrait + 20) {
			_result = cmd - kCmdPickTrait;
			close();
		} else if (cmd == kCmdRemoveTrait) {
			_result = kRemoved;
			close();
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	const Common::Array<Graphics::Surface *> &_icons;
	const int _current;
	int _result = kCancelled;
	GUI::StaticTextWidget *_title;
	Common::Array<GUI::PicButtonWidget *> _buttons;
	GUI::ButtonWidget *_remove;
	GUI::ButtonWidget *_cancel;
};

// --- Allergic Cliffs ---

enum {
	kCmdCliffsSlot = 'CLS0', // + slot
	kCmdCliffsSwap = 'CLSW',
	kCmdCliffsJoin = 'CLJN',
	kCmdCliffsCheck = 'CLCK',
	kCmdCliffsClear = 'CLCL'
};

constexpr int kResultLineCount = 6;

// Both bridges on the 640x480 cliffs screen, and the row between them. A crop
// of either bridge alone looks much like the other, so each picture shows
// both and darkens the one it does not mean.
const Common::Rect kBridgesArea(90, 58, 520, 270);
constexpr int kBridgesSplitY = 165;

/**
 * The rule as the INFACT expression tool lays it out: IF one of these traits,
 * THEN this bridge, ELSE the other one. The traits are the Zoombini maker's
 * icons, and the bridges are cut from the screen as it stood when F3 was
 * pressed.
 */
class ZoombiniCliffsDialog : public GUI::Dialog {
public:
	ZoombiniCliffsDialog(const Common::Array<Graphics::Surface *> &icons, Graphics::Surface *const bridges[2],
						 ZoombiniCliffsRule &guess, const Common::Array<ZoombiniCliffsSighting> &seen,
						 const Common::Array<bool> &cliffsSendUpper)
		: GUI::Dialog(0, 0, 1, 1), _icons(icons), _bridges(bridges), _guess(guess), _seen(seen), _cliffsSendUpper(cliffsSendUpper) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Allergic Cliffs: what is the rule?"), Graphics::kTextAlignCenter);
		_if = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("IF"), Graphics::kTextAlignLeft);
		_then = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("THEN"), Graphics::kTextAlignLeft);
		_else = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("ELSE"), Graphics::kTextAlignLeft);
		for (int i = 0; i < ZoombiniCliffsRule::kSlotCount; i++) {
			if (0 < i)
				_ors.push_back(new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("or"),
													 Common::U32String("Click to switch between \"or\" and \"and\""), kCmdCliffsJoin));
			_slots.push_back(new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String("Click to choose a trait"), kCmdCliffsSlot + i));
		}
		for (int i = 0; i < 2; i++) {
			_lanes[i] = new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String("Click to swap the bridges"), kCmdCliffsSwap);
			_lanes[i]->setButtonDisplay(true);
		}
		for (int i = 0; i < kResultLineCount; i++)
			_results.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignLeft,
														 Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
		_check = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Check"), Common::U32String("Test the rule on the Zoombinis that have met the cliffs"), kCmdCliffsCheck);
		_clear = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Clear"), Common::U32String(), kCmdCliffsClear);
		_close = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Close"), Common::U32String(), GUI::kCloseCmd);
	}

	void open() override {
		GUI::Dialog::open();
		showGuess();
	}

	void reflowLayout() override {
		const Metrics m;
		const int iconW = m.px(_icons[0]->w) + 2 * m.gap, iconH = m.px(_icons[0]->h) + 2 * m.gap;
		const int labelW = g_gui.getStringWidth("ELSE") + 2 * m.gap;
		const int orW = g_gui.getStringWidth("and") + 6 * m.gap;
		const int slotsW = ZoombiniCliffsRule::kSlotCount * iconW + (ZoombiniCliffsRule::kSlotCount - 1) * orW;
		const int laneW = _bridges[0] ? m.px(_bridges[0]->w) + 2 * m.gap : m.buttonW;
		const int laneH = _bridges[0] ? m.px(_bridges[0]->h) + 2 * m.gap : m.rowH;
		const int innerW = MAX(MAX(labelW + slotsW, 3 * m.buttonW + 2 * m.gap),
							   g_gui.getStringWidth("Pim (spiky hair, one eye, a red nose and wheels) belongs on the bottom bridge."));
		_w = 2 * m.margin + innerW;
		_h = 2 * m.margin + m.lineH + 2 * m.gap + iconH + 2 * m.gap + 2 * laneH + m.gap + 2 * m.gap + kResultLineCount * m.lineH + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);

		int y = m.margin;
		_title->setPos(m.margin, y);
		_title->setSize(innerW, m.lineH);
		y += m.lineH + 2 * m.gap;
		_if->setPos(m.margin, y + (iconH - m.lineH) / 2);
		_if->setSize(labelW, m.lineH);
		for (int i = 0; i < ZoombiniCliffsRule::kSlotCount; i++) {
			const int x = m.margin + labelW + i * (iconW + orW);
			if (0 < i) {
				_ors[i - 1]->setPos(x - orW + m.gap, y + (iconH - m.rowH) / 2);
				_ors[i - 1]->setSize(orW - 2 * m.gap, m.rowH);
			}
			_slots[i]->setPos(x, y);
			_slots[i]->setSize(iconW, iconH);
		}
		y += iconH + 2 * m.gap;
		GUI::StaticTextWidget *laneLabels[2] = {_then, _else};
		for (int i = 0; i < 2; i++) {
			laneLabels[i]->setPos(m.margin, y + (laneH - m.lineH) / 2);
			laneLabels[i]->setSize(labelW, m.lineH);
			_lanes[i]->setPos(m.margin + labelW, y);
			_lanes[i]->setSize(laneW, laneH);
			y += laneH + m.gap;
		}
		y += 2 * m.gap;
		for (GUI::StaticTextWidget *line : _results) {
			line->setPos(m.margin, y);
			line->setSize(innerW, m.lineH);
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
		if (kCmdCliffsSlot <= cmd && cmd < kCmdCliffsSlot + ZoombiniCliffsRule::kSlotCount) {
			editSlot(cmd - kCmdCliffsSlot);
		} else if (cmd == kCmdCliffsJoin) {
			_guess._allRequired = !_guess._allRequired;
			edited();
		} else if (cmd == kCmdCliffsSwap) {
			_guess._listedGoUpper = !_guess._listedGoUpper;
			edited();
		} else if (cmd == kCmdCliffsClear) {
			_guess.clear();
			edited();
		} else if (cmd == kCmdCliffsCheck) {
			setResults(check());
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	void editSlot(int slot) {
		const int current = 0 <= _guess._kinds[slot] ? _guess._kinds[slot] * 5 + _guess._values[slot] - 1 : -1;
		ZoombiniTraitPickDialog picker(_icons, current);
		picker.runModal();
		const int result = picker.getResult();
		if (result == ZoombiniTraitPickDialog::kCancelled)
			return;
		if (result == ZoombiniTraitPickDialog::kRemoved) {
			// Close the gap so the filled slots stay together on the left.
			for (int i = slot; i + 1 < ZoombiniCliffsRule::kSlotCount; i++) {
				_guess._kinds[i] = _guess._kinds[i + 1];
				_guess._values[i] = _guess._values[i + 1];
			}
			_guess._kinds[ZoombiniCliffsRule::kSlotCount - 1] = -1;
			_guess._values[ZoombiniCliffsRule::kSlotCount - 1] = 0;
		} else {
			_guess._kinds[slot] = static_cast<int8>(result / 5);
			_guess._values[slot] = static_cast<byte>(result % 5 + 1);
		}
		edited();
	}

	void edited() {
		showGuess();
		// A verdict on the old rule would be misleading next to the new one.
		setResults(Common::Array<Common::String>());
	}

	/**
	 * Show the filled slots and one empty one after them, so the dialog does
	 * not hint at how many traits the cliffs' rule has.
	 */
	void showGuess() {
		int filled = 0;
		while (filled < ZoombiniCliffsRule::kSlotCount && 0 <= _guess._kinds[filled])
			filled++;
		for (int i = 0; i < ZoombiniCliffsRule::kSlotCount; i++) {
			const bool visible = i <= filled;
			_slots[i]->setVisible(visible);
			_slots[i]->setButtonDisplay(true);
			if (0 < i) {
				_ors[i - 1]->setVisible(i < filled);
				_ors[i - 1]->setLabel(Common::U32String(_guess._allRequired ? "and" : "or"));
			}
			if (visible && i < filled) {
				const int idx = _guess._kinds[i] * 5 + _guess._values[i] - 1;
				_slots[i]->setGfx(_icons[2 * idx], GUI::kPicButtonStateEnabled, true);
				_slots[i]->setGfx(_icons[2 * idx + 1], GUI::kPicButtonHighlight, true);
				_slots[i]->setGfx(_icons[2 * idx + 1], GUI::kPicButtonStatePressed, true);
			} else if (visible) {
				Common::SharedPtr<Graphics::ManagedSurface> none;
				_slots[i]->setGfx(none, GUI::kPicButtonStateEnabled);
				_slots[i]->setGfx(none, GUI::kPicButtonHighlight);
				_slots[i]->setGfx(none, GUI::kPicButtonStatePressed);
			}
		}
		for (int i = 0; i < 2; i++) {
			// THEN shows the bridge the listed traits take; ELSE the other.
			const bool upper = (i == 0) == _guess._listedGoUpper;
			Graphics::Surface *bridge = _bridges[upper ? 0 : 1];
			if (bridge)
				_lanes[i]->setGfx(bridge, GUI::kPicButtonStateEnabled, true);
			else
				_lanes[i]->setTooltip(Common::U32String(bridgeName(upper)));
		}
		g_gui.scheduleTopDialogRedraw();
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
			lines.push_back("Choose at least one trait first: click the box after IF.");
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
		if (!misses.empty()) {
			lines.push_back(Common::String::format("Your rule fits %u of the %u Zoombinis that have met the cliffs.",
												   _seen.size() - misses.size(), _seen.size()));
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

		lines.push_back(Common::String::format("Your rule fits all %u Zoombinis that have met the cliffs.", _seen.size()));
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

	const Common::Array<Graphics::Surface *> &_icons;
	Graphics::Surface *const *_bridges;
	ZoombiniCliffsRule &_guess;
	const Common::Array<ZoombiniCliffsSighting> &_seen;
	const Common::Array<bool> &_cliffsSendUpper;
	GUI::StaticTextWidget *_title;
	GUI::StaticTextWidget *_if;
	GUI::StaticTextWidget *_then;
	GUI::StaticTextWidget *_else;
	Common::Array<GUI::ButtonWidget *> _ors;
	Common::Array<GUI::PicButtonWidget *> _slots;
	GUI::PicButtonWidget *_lanes[2];
	Common::Array<GUI::StaticTextWidget *> _results;
	GUI::ButtonWidget *_check;
	GUI::ButtonWidget *_clear;
	GUI::ButtonWidget *_close;
};

// --- Pizza Pass ---

enum {
	kCmdPizzaMark = 'PZ00', // + troll * kToppingCount + topping
	kCmdPizzaClear = 'PZCL',
	kCmdPizzaOrders = 'PZOR',
	kCmdOrderSlot = 'PO00', // + troll * kOrderSlotCount + slot
	kCmdOrderCheck = 'POCK',
	kCmdOrderClear = 'POCL',
	kCmdPickTopping = 'PT00', // + topping
	kCmdRemoveTopping = 'PTRM'
};

/** Most toppings one troll can want: level 2 can give Willa all six. */
constexpr int kOrderSlotCount = 6;

const char *const kTrollNames[ZoombiniPizzaNotes::kTrollCount] = {"Arno", "Willa", "Shyler"};
const char *const kToppingNames[ZoombiniPizzaNotes::kToppingCount] = {
	"Olives", "Green peppers", "Pepperoni", "Mushrooms", "Cheese", "Cherry", "Whipped cream", "Chocolate sauce"};
const char *const kMarkLabels[3] = {"", "Yes", "No"};
const char *const kToppingPhrases[ZoombiniPizzaNotes::kToppingCount] = {
	"olives", "green peppers", "pepperoni", "mushrooms", "cheese", "a cherry", "whipped cream", "chocolate sauce"};

/** "the pizza with olives and cheese", or "the meal with ..." once there is a sundae in it. */
Common::String describeMeal(byte meal) {
	Common::Array<const char *> parts;
	for (int i = 0; i < ZoombiniPizzaNotes::kToppingCount; i++) {
		if (meal & (1 << i))
			parts.push_back(kToppingPhrases[i]);
	}
	if (parts.empty())
		return "the plain pizza";
	Common::String s = (meal & 0xE0) ? "the meal with " : "the pizza with ";
	for (uint i = 0; i < parts.size(); i++) {
		if (0 < i)
			s += (i + 1 == parts.size()) ? " and " : ", ";
		s += parts[i];
	}
	return s;
}

// PIZZA.MHK: the machine's topping buttons are tBMP 7000 frames 69-84, a
// plain and a pressed frame for each topping in ToppingKind order. Each
// troll's tBMP (8000 Arno, 9000 Willa, 10000 Shyler) opens with a standing pose.
constexpr uint16 kToppingButtonsId = 7000;
constexpr uint kFirstToppingButtonFrame = 69;
const uint16 kTrollBitmapIds[ZoombiniPizzaNotes::kTrollCount] = {8000, 9000, 10000};
constexpr uint kTrollStandingFrame = 1;

/** The machine's topping buttons for this level; closes with the choice. */
class ZoombiniToppingPickDialog : public GUI::Dialog {
public:
	static constexpr int kCancelled = -2;
	static constexpr int kRemoved = -1;

	ZoombiniToppingPickDialog(const Common::Array<int> &toppings, const Common::Array<Graphics::Surface *> &pictures, bool canRemove)
		: GUI::Dialog(0, 0, 1, 1), _toppings(toppings), _pictures(pictures) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Choose a topping"), Graphics::kTextAlignCenter);
		for (int topping : _toppings) {
			GUI::PicButtonWidget *button = new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String(kToppingNames[topping]), kCmdPickTopping + topping);
			button->setButtonDisplay(true);
			_buttons.push_back(button);
		}
		_remove = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Remove"), Common::U32String(), kCmdRemoveTopping);
		_cancel = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Cancel"), Common::U32String(), GUI::kCloseCmd);
		_remove->setEnabled(canRemove);
	}

	int getResult() const { return _result; }

	void open() override {
		GUI::Dialog::open();
		for (uint i = 0; i < _buttons.size(); i++) {
			if (_pictures[_toppings[i]])
				_buttons[i]->setGfx(_pictures[_toppings[i]], GUI::kPicButtonStateEnabled, true);
		}
	}

	void reflowLayout() override {
		const Metrics m;
		const int cellW = m.px(60), cellH = m.px(40);
		const int columns = 4;
		const int rows = (_buttons.size() + columns - 1) / columns;
		const int gridW = columns * cellW + (columns - 1) * m.gap;
		const int innerW = MAX(gridW, 2 * m.buttonW + m.gap);
		_w = 2 * m.margin + innerW;
		_h = 2 * m.margin + m.lineH + 2 * m.gap + rows * (cellH + m.gap) + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);
		_title->setPos(m.margin, m.margin);
		_title->setSize(innerW, m.lineH);
		const int gridX = m.margin + (innerW - gridW) / 2, gridY = m.margin + m.lineH + 2 * m.gap;
		for (uint i = 0; i < _buttons.size(); i++) {
			_buttons[i]->setPos(gridX + (i % columns) * (cellW + m.gap), gridY + (i / columns) * (cellH + m.gap));
			_buttons[i]->setSize(cellW, cellH);
		}
		const int footerY = _h - m.margin - m.rowH;
		_remove->setPos(m.margin, footerY);
		_remove->setSize(m.buttonW, m.rowH);
		_cancel->setPos(_w - m.margin - m.buttonW, footerY);
		_cancel->setSize(m.buttonW, m.rowH);
		GUI::Dialog::reflowLayout();
	}

	void handleCommand(GUI::CommandSender *sender, uint32 cmd, uint32 data) override {
		if (kCmdPickTopping <= cmd && cmd < kCmdPickTopping + ZoombiniPizzaNotes::kToppingCount) {
			_result = cmd - kCmdPickTopping;
			close();
		} else if (cmd == kCmdRemoveTopping) {
			_result = kRemoved;
			close();
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	const Common::Array<int> &_toppings;
	const Common::Array<Graphics::Surface *> &_pictures;
	int _result = kCancelled;
	GUI::StaticTextWidget *_title;
	Common::Array<GUI::PicButtonWidget *> _buttons;
	GUI::ButtonWidget *_remove;
	GUI::ButtonWidget *_cancel;
};

/**
 * The expressions under the INFACT data table, as pictures: for each troll,
 * the toppings it wants, joined by "and", and nothing else. Check holds each
 * order up against the meals the player has watched that troll taste: a
 * troll throws away a meal with any topping it does not want, asks for more
 * when everything on it is wanted but something is missing, and eats exactly
 * its order. So the check tells the player nothing the trolls have not.
 */
class ZoombiniPizzaOrdersDialog : public GUI::Dialog {
public:
	ZoombiniPizzaOrdersDialog(ZoombiniPizzaNotes &notes, int trollCount, const Common::Array<int> &toppings,
							  const Common::Array<Graphics::Surface *> &trollPictures, const Common::Array<Graphics::Surface *> &toppingPictures,
							  const Common::Array<ZoombiniPizzaTasting> &tastings)
		: GUI::Dialog(0, 0, 1, 1), _notes(notes), _trollCount(trollCount), _toppings(toppings),
		  _trollPictures(trollPictures), _toppingPictures(toppingPictures), _tastings(tastings) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("What does each troll want, and nothing else?"), Graphics::kTextAlignCenter);
		for (int t = 0; t < _trollCount; t++) {
			_trollLabels.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(kTrollNames[t]), Graphics::kTextAlignLeft));
			_trollImages.push_back(new GUI::GraphicsWidget(this, 0, 0, 1, 1, Common::U32String(kTrollNames[t])));
			for (int i = 0; i < kOrderSlotCount; i++) {
				if (0 < i)
					_ands.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("and"), Graphics::kTextAlignCenter,
															  Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
				GUI::PicButtonWidget *slot = new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String("Click to choose a topping"),
																	  kCmdOrderSlot + t * kOrderSlotCount + i);
				slot->setButtonDisplay(true);
				_slots.push_back(slot);
			}
		}
		for (int i = 0; i < kResultLineCount; i++)
			_results.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignLeft,
														 Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
		_check = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Check"), Common::U32String("Test the orders on the meals the trolls have tasted"), kCmdOrderCheck);
		_clear = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Clear"), Common::U32String(), kCmdOrderClear);
		_close = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Close"), Common::U32String(), GUI::kCloseCmd);
	}

	void open() override {
		GUI::Dialog::open();
		for (int t = 0; t < _trollCount; t++) {
			if (_trollPictures[t]) {
				_trollLabels[t]->setVisible(false);
				_trollImages[t]->setGfx(_trollPictures[t], true);
			} else {
				_trollImages[t]->setVisible(false);
			}
		}
		showOrders();
	}

	void reflowLayout() override {
		const Metrics m;
		int trollW = g_gui.getStringWidth("Shyler"), trollH = 0;
		for (int t = 0; t < _trollCount; t++) {
			if (_trollPictures[t]) {
				trollW = MAX(trollW, m.px(_trollPictures[t]->w));
				trollH = MAX(trollH, m.px(_trollPictures[t]->h));
			}
		}
		trollW += 2 * m.gap;
		const int slotW = m.px(60), slotH = m.px(40);
		const int rowH = MAX(trollH, slotH);
		const int andW = g_gui.getStringWidth("and") + 2 * m.gap;
		const int rowW = trollW + kOrderSlotCount * slotW + (kOrderSlotCount - 1) * andW;
		const int innerW = MAX(MAX(rowW, 3 * m.buttonW + 2 * m.gap),
							   g_gui.getStringWidth("Shyler: by your order he would have asked for more; he threw it away."));
		_w = 2 * m.margin + innerW;
		_h = 2 * m.margin + m.lineH + 2 * m.gap + _trollCount * (rowH + m.gap) + 2 * m.gap + kResultLineCount * m.lineH + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);

		int y = m.margin;
		_title->setPos(m.margin, y);
		_title->setSize(innerW, m.lineH);
		y += m.lineH + 2 * m.gap;
		for (int t = 0; t < _trollCount; t++) {
			_trollLabels[t]->setPos(m.margin, y + (rowH - m.lineH) / 2);
			_trollLabels[t]->setSize(trollW, m.lineH);
			const int w = _trollPictures[t] ? m.px(_trollPictures[t]->w) : 1;
			const int h = _trollPictures[t] ? m.px(_trollPictures[t]->h) : 1;
			_trollImages[t]->setPos(m.margin + (trollW - w) / 2, y + (rowH - h) / 2);
			_trollImages[t]->setSize(w, h);
			for (int i = 0; i < kOrderSlotCount; i++) {
				const int x = m.margin + trollW + i * (slotW + andW);
				if (0 < i) {
					GUI::StaticTextWidget *joiner = _ands[t * (kOrderSlotCount - 1) + i - 1];
					joiner->setPos(x - andW, y + (rowH - m.lineH) / 2);
					joiner->setSize(andW, m.lineH);
				}
				GUI::PicButtonWidget *slot = _slots[t * kOrderSlotCount + i];
				slot->setPos(x, y + (rowH - slotH) / 2);
				slot->setSize(slotW, slotH);
			}
			y += rowH + m.gap;
		}
		y += 2 * m.gap;
		for (GUI::StaticTextWidget *line : _results) {
			line->setPos(m.margin, y);
			line->setSize(innerW, m.lineH);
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
		if (kCmdOrderSlot <= cmd && cmd < kCmdOrderSlot + static_cast<uint32>(_trollCount * kOrderSlotCount)) {
			editSlot((cmd - kCmdOrderSlot) / kOrderSlotCount, (cmd - kCmdOrderSlot) % kOrderSlotCount);
		} else if (cmd == kCmdOrderClear) {
			_notes.clearOrders();
			edited();
		} else if (cmd == kCmdOrderCheck) {
			setResults(check());
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	/** The toppings in @p order, in machine order: slot i shows the i-th. */
	static Common::Array<int> toppingsOf(byte order) {
		Common::Array<int> list;
		for (int i = 0; i < ZoombiniPizzaNotes::kToppingCount; i++) {
			if (order & (1 << i))
				list.push_back(i);
		}
		return list;
	}

	void editSlot(int troll, int slot) {
		const Common::Array<int> chosen = toppingsOf(_notes._orders[troll]);
		const bool filled = slot < static_cast<int>(chosen.size());
		ZoombiniToppingPickDialog picker(_toppings, _toppingPictures, filled);
		picker.runModal();
		const int result = picker.getResult();
		if (result == ZoombiniToppingPickDialog::kCancelled)
			return;
		byte &order = _notes._orders[troll];
		if (filled)
			order &= ~(1 << chosen[slot]);
		if (0 <= result)
			order |= 1 << result;
		edited();
	}

	void edited() {
		showOrders();
		setResults(Common::Array<Common::String>());
	}

	/** Each troll's toppings, then one empty box, as at the cliffs. */
	void showOrders() {
		for (int t = 0; t < _trollCount; t++) {
			const Common::Array<int> chosen = toppingsOf(_notes._orders[t]);
			for (int i = 0; i < kOrderSlotCount; i++) {
				GUI::PicButtonWidget *slot = _slots[t * kOrderSlotCount + i];
				const bool visible = i <= static_cast<int>(chosen.size());
				slot->setVisible(visible);
				if (0 < i)
					_ands[t * (kOrderSlotCount - 1) + i - 1]->setVisible(i < static_cast<int>(chosen.size()));
				Common::SharedPtr<Graphics::ManagedSurface> none;
				slot->setGfx(none, GUI::kPicButtonStateEnabled);
				slot->setTooltip(Common::U32String("Click to choose a topping"));
				if (visible && i < static_cast<int>(chosen.size())) {
					slot->setTooltip(Common::U32String(kToppingNames[chosen[i]]));
					if (_toppingPictures[chosen[i]])
						slot->setGfx(_toppingPictures[chosen[i]], GUI::kPicButtonStateEnabled, true);
				}
			}
		}
		g_gui.scheduleTopDialogRedraw();
	}

	void setResults(const Common::Array<Common::String> &lines) {
		for (uint i = 0; i < _results.size(); i++)
			_results[i]->setLabel(Common::U32String(i < lines.size() ? lines[i] : Common::String()));
		g_gui.scheduleTopDialogRedraw();
	}

	static const char *reactionPhrase(ZoombiniPizzaTasting::Reaction reaction) {
		switch (reaction) {
		case ZoombiniPizzaTasting::kThrown:
			return "thrown it away";
		case ZoombiniPizzaTasting::kMore:
			return "asked for more";
		default:
			return "eaten it";
		}
	}

	static const char *reactionPast(ZoombiniPizzaTasting::Reaction reaction) {
		switch (reaction) {
		case ZoombiniPizzaTasting::kThrown:
			return "threw it away";
		case ZoombiniPizzaTasting::kMore:
			return "asked for more";
		default:
			return "ate it";
		}
	}

	/** Two lines a troll at most, so three trolls fit. */
	Common::Array<Common::String> check() const {
		Common::Array<Common::String> lines;
		for (int t = 0; t < _trollCount; t++) {
			const char *name = kTrollNames[t];
			uint tasted = 0;
			const ZoombiniPizzaTasting *miss = nullptr;
			for (const ZoombiniPizzaTasting &tasting : _tastings) {
				if (tasting._troll != t)
					continue;
				tasted++;
				if (!miss && ZoombiniPizzaTasting::react(_notes._orders[t], tasting._meal) != tasting._reaction)
					miss = &tasting;
			}
			if (_notes._orders[t] == 0) {
				lines.push_back(Common::String::format("%s: no order written yet.", name));
			} else if (tasted == 0) {
				lines.push_back(Common::String::format("%s hasn't tasted anything yet.", name));
			} else if (miss) {
				const ZoombiniPizzaTasting::Reaction predicted = ZoombiniPizzaTasting::react(_notes._orders[t], miss->_meal);
				lines.push_back(Common::String::format("%s: %s doesn't fit.", name, describeMeal(miss->_meal).c_str()));
				lines.push_back(Common::String::format("  By your order %s would have %s, but %s %s.", name,
													   reactionPhrase(predicted), name, reactionPast(miss->_reaction)));
			} else {
				lines.push_back(Common::String::format("%s: your order fits all %u meal%s %s has tasted.", name, tasted,
													   tasted == 1 ? "" : "s", name));
			}
		}
		return lines;
	}

	ZoombiniPizzaNotes &_notes;
	const int _trollCount;
	const Common::Array<int> &_toppings;
	const Common::Array<Graphics::Surface *> &_trollPictures;
	const Common::Array<Graphics::Surface *> &_toppingPictures;
	const Common::Array<ZoombiniPizzaTasting> &_tastings;
	GUI::StaticTextWidget *_title;
	Common::Array<GUI::StaticTextWidget *> _trollLabels;
	Common::Array<GUI::GraphicsWidget *> _trollImages;
	Common::Array<GUI::StaticTextWidget *> _ands;
	Common::Array<GUI::PicButtonWidget *> _slots;
	Common::Array<GUI::StaticTextWidget *> _results;
	GUI::ButtonWidget *_check;
	GUI::ButtonWidget *_clear;
	GUI::ButtonWidget *_close;
};

/** The data table from the INFACT version of Pizza Pass: toppings down the side, trolls across the top. */
class ZoombiniPizzaDialog : public GUI::Dialog {
public:
	ZoombiniPizzaDialog(ZoombiniPizzaNotes &notes, int trollCount, const Common::Array<int> &toppings,
						const Common::Array<Graphics::Surface *> &trollPictures, const Common::Array<Graphics::Surface *> &toppingPictures,
						const Common::Array<ZoombiniPizzaTasting> &tastings)
		: GUI::Dialog(0, 0, 1, 1), _notes(notes), _trollCount(trollCount), _toppings(toppings),
		  _trollPictures(trollPictures), _toppingPictures(toppingPictures), _tastings(tastings) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Pizza Pass: what does each troll want?"), Graphics::kTextAlignCenter);
		for (int t = 0; t < _trollCount; t++) {
			_trollLabels.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(kTrollNames[t]), Graphics::kTextAlignCenter));
			_trollImages.push_back(new GUI::GraphicsWidget(this, 0, 0, 1, 1, Common::U32String(kTrollNames[t])));
		}
		for (uint row = 0; row < _toppings.size(); row++) {
			const int topping = _toppings[row];
			_toppingLabels.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(kToppingNames[topping]), Graphics::kTextAlignLeft,
															   Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
			_toppingImages.push_back(new GUI::GraphicsWidget(this, 0, 0, 1, 1, Common::U32String(kToppingNames[topping])));
			for (int t = 0; t < _trollCount; t++)
				_cells.push_back(new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String(kMarkLabels[_notes._marks[t][topping]]),
													   Common::U32String("Click for Yes, again for No, again to clear"),
													   kCmdPizzaMark + t * ZoombiniPizzaNotes::kToppingCount + topping));
		}
		_clear = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Clear"), Common::U32String(), kCmdPizzaClear);
		_orders = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Orders"), Common::U32String("Write down what each troll wants"), kCmdPizzaOrders);
		_close = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Close"), Common::U32String(), GUI::kCloseCmd);
	}

	void open() override {
		GUI::Dialog::open();
		// A picture replaces its name wherever the picture loaded.
		for (int t = 0; t < _trollCount; t++)
			showPicture(_trollImages[t], _trollLabels[t], _trollPictures[t]);
		for (uint row = 0; row < _toppings.size(); row++)
			showPicture(_toppingImages[row], _toppingLabels[row], _toppingPictures[_toppings[row]]);
	}

	void reflowLayout() override {
		const Metrics m;
		int trollW = 0, trollH = m.lineH;
		for (int t = 0; t < _trollCount; t++) {
			if (_trollPictures[t]) {
				trollW = MAX(trollW, m.px(_trollPictures[t]->w));
				trollH = MAX(trollH, m.px(_trollPictures[t]->h));
			}
		}
		int toppingW = g_gui.getStringWidth("Chocolate sauce"), rowH = m.rowH;
		for (int topping : _toppings) {
			if (_toppingPictures[topping]) {
				toppingW = MAX(toppingW, m.px(_toppingPictures[topping]->w));
				rowH = MAX(rowH, m.px(_toppingPictures[topping]->h));
			}
		}
		toppingW += 2 * m.gap;
		const int cellW = MAX(MAX(trollW, g_gui.getStringWidth("Shyler")), m.px(48)) + 2 * m.gap;
		const int gridW = toppingW + _trollCount * (cellW + m.gap);
		const int innerW = MAX(MAX(gridW, 3 * m.buttonW + 3 * m.gap), g_gui.getStringWidth("Pizza Pass: what does each troll want?"));
		_w = 2 * m.margin + innerW;
		_h = 2 * m.margin + m.lineH + 2 * m.gap + trollH + m.gap + _toppings.size() * (rowH + m.gap) + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);

		int y = m.margin;
		_title->setPos(m.margin, y);
		_title->setSize(innerW, m.lineH);
		y += m.lineH + 2 * m.gap;
		const int gridX = m.margin + (innerW - gridW) / 2;
		for (int t = 0; t < _trollCount; t++) {
			const int x = gridX + toppingW + t * (cellW + m.gap);
			_trollLabels[t]->setPos(x, y + trollH - m.lineH);
			_trollLabels[t]->setSize(cellW, m.lineH);
			const int w = _trollPictures[t] ? m.px(_trollPictures[t]->w) : 1;
			const int h = _trollPictures[t] ? m.px(_trollPictures[t]->h) : 1;
			_trollImages[t]->setPos(x + (cellW - w) / 2, y + trollH - h);
			_trollImages[t]->setSize(w, h);
		}
		y += trollH + m.gap;
		for (uint row = 0; row < _toppings.size(); row++) {
			const Graphics::Surface *picture = _toppingPictures[_toppings[row]];
			_toppingLabels[row]->setPos(gridX, y + (rowH - m.lineH) / 2);
			_toppingLabels[row]->setSize(toppingW, m.lineH);
			const int w = picture ? m.px(picture->w) : 1;
			const int h = picture ? m.px(picture->h) : 1;
			_toppingImages[row]->setPos(gridX + (toppingW - w) / 2, y + (rowH - h) / 2);
			_toppingImages[row]->setSize(w, h);
			for (int t = 0; t < _trollCount; t++) {
				GUI::ButtonWidget *cell = _cells[row * _trollCount + t];
				cell->setPos(gridX + toppingW + t * (cellW + m.gap), y + (rowH - m.rowH) / 2);
				cell->setSize(cellW, m.rowH);
			}
			y += rowH + m.gap;
		}
		const int footerY = _h - m.margin - m.rowH;
		_clear->setPos(m.margin, footerY);
		_clear->setSize(m.buttonW, m.rowH);
		_orders->setPos(m.margin + m.buttonW + m.gap, footerY);
		_orders->setSize(m.buttonW, m.rowH);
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
			_notes.clearMarks();
			refreshCells();
		} else if (cmd == kCmdPizzaOrders) {
			ZoombiniPizzaOrdersDialog orders(_notes, _trollCount, _toppings, _trollPictures, _toppingPictures, _tastings);
			orders.runModal();
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	static void showPicture(GUI::GraphicsWidget *image, GUI::StaticTextWidget *label, const Graphics::Surface *picture) {
		if (!picture) {
			image->setVisible(false);
			return;
		}
		label->setVisible(false);
		image->setGfx(picture, true);
	}

	void refreshCells() {
		for (uint row = 0; row < _toppings.size(); row++)
			for (int t = 0; t < _trollCount; t++)
				_cells[row * _trollCount + t]->setLabel(Common::U32String(kMarkLabels[_notes._marks[t][_toppings[row]]]));
		g_gui.scheduleTopDialogRedraw();
	}

	ZoombiniPizzaNotes &_notes;
	const int _trollCount;
	const Common::Array<int> &_toppings;
	const Common::Array<Graphics::Surface *> &_trollPictures;
	const Common::Array<Graphics::Surface *> &_toppingPictures;
	const Common::Array<ZoombiniPizzaTasting> &_tastings;
	GUI::StaticTextWidget *_title;
	Common::Array<GUI::StaticTextWidget *> _trollLabels;
	Common::Array<GUI::GraphicsWidget *> _trollImages;
	Common::Array<GUI::StaticTextWidget *> _toppingLabels;
	Common::Array<GUI::GraphicsWidget *> _toppingImages;
	Common::Array<GUI::ButtonWidget *> _cells;
	GUI::ButtonWidget *_clear;
	GUI::ButtonWidget *_orders;
	GUI::ButtonWidget *_close;
};

// --- Mudball Wall ---

enum {
	kCmdKeySetting = 'MKS0', // + axis
	kCmdKeyHeader = 'MKH0', // + axis * 5 + position
	kCmdKeyShift = 'MKSH',
	kCmdKeyCheck = 'MKCK',
	kCmdKeyClear = 'MKCL',
	kCmdPickPicture = 'PP00', // + index
	kCmdRemovePicture = 'PPRM'
};

// NET.MHK tBMP 10000 holds the machine's buttons: for each setting, a plain
// and a pressed frame for each of its five values. These are 0-based frame
// indices; the page's scripts count from 1.
const uint kSettingFirstFrame[3] = {3, 13, 23};
constexpr uint16 kMudballButtonsId = 10000;
const char *const kSettingNames[3] = {"drop colour", "shape", "colour"};
const char *const kSettingValueNames[3][5] = {
	{"yellow", "blue", "green", "red", "purple"},
	{"rectangle", "triangle", "star", "circle", "diamond"},
	{"yellow", "blue", "green", "red", "purple"},
};

/** "the red star", or "the red star with a blue drop" once there are drops. */
Common::String describeMudball(const int16 values[3], bool spots) {
	Common::String s = Common::String::format("the %s %s", kSettingValueNames[2][values[2] % 5], kSettingValueNames[1][values[1] % 5]);
	if (spots)
		s += Common::String::format(" with a %s drop", kSettingValueNames[0][values[0] % 5]);
	return s;
}

Common::String describeSlot(int slot, bool spots) {
	if (spots)
		return Common::String::format("row %d, column %d, spot %d", slot / 25 + 1, slot % 25 / 5 + 1, slot % 5 + 1);
	return Common::String::format("row %d, column %d", slot / 5 + 1, slot % 5 + 1);
}

/** A row of pictures to choose one from. */
class ZoombiniPicturePickDialog : public GUI::Dialog {
public:
	static constexpr int kCancelled = -2;
	static constexpr int kRemoved = -1;

	ZoombiniPicturePickDialog(const Common::String &title, Graphics::Surface *const *pictures, const char *const *names, int count, bool canRemove)
		: GUI::Dialog(0, 0, 1, 1), _pictures(pictures), _count(count) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(title), Graphics::kTextAlignCenter);
		for (int i = 0; i < _count; i++) {
			GUI::PicButtonWidget *button = new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String(names[i]), kCmdPickPicture + i);
			button->setButtonDisplay(true);
			_buttons.push_back(button);
		}
		_remove = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Remove"), Common::U32String(), kCmdRemovePicture);
		_cancel = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Cancel"), Common::U32String(), GUI::kCloseCmd);
		_remove->setEnabled(canRemove);
	}

	int getResult() const { return _result; }

	void open() override {
		GUI::Dialog::open();
		for (int i = 0; i < _count; i++) {
			if (_pictures[i])
				_buttons[i]->setGfx(_pictures[i], GUI::kPicButtonStateEnabled, true);
		}
	}

	void reflowLayout() override {
		const Metrics m;
		const int cell = m.px(56);
		const int gridW = _count * cell + (_count - 1) * m.gap;
		const int innerW = MAX(MAX(gridW, 2 * m.buttonW + m.gap), g_gui.getStringWidth(_title->getLabel()));
		_w = 2 * m.margin + innerW;
		_h = 2 * m.margin + m.lineH + 2 * m.gap + cell + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);
		_title->setPos(m.margin, m.margin);
		_title->setSize(innerW, m.lineH);
		const int gridX = m.margin + (innerW - gridW) / 2, gridY = m.margin + m.lineH + 2 * m.gap;
		for (int i = 0; i < _count; i++) {
			_buttons[i]->setPos(gridX + i * (cell + m.gap), gridY);
			_buttons[i]->setSize(cell, cell);
		}
		const int footerY = _h - m.margin - m.rowH;
		_remove->setPos(m.margin, footerY);
		_remove->setSize(m.buttonW, m.rowH);
		_cancel->setPos(_w - m.margin - m.buttonW, footerY);
		_cancel->setSize(m.buttonW, m.rowH);
		GUI::Dialog::reflowLayout();
	}

	void handleCommand(GUI::CommandSender *sender, uint32 cmd, uint32 data) override {
		if (kCmdPickPicture <= cmd && cmd < kCmdPickPicture + static_cast<uint32>(_count)) {
			_result = cmd - kCmdPickPicture;
			close();
		} else if (cmd == kCmdRemovePicture) {
			_result = kRemoved;
			close();
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	Graphics::Surface *const *_pictures;
	const int _count;
	int _result = kCancelled;
	GUI::StaticTextWidget *_title;
	Common::Array<GUI::PicButtonWidget *> _buttons;
	GUI::ButtonWidget *_remove;
	GUI::ButtonWidget *_cancel;
};

/**
 * The key laid out like the wall: a heading over each column, one beside
 * each row, and from level 3 one for each spot inside a square. Check holds
 * the key up against the mudballs already fired, which stay on the wall
 * where they hit; it says nothing about a mudball not yet thrown.
 */
class ZoombiniMudballKeyDialog : public GUI::Dialog {
public:
	ZoombiniMudballKeyDialog(ZoombiniMudballKey &key, bool spots, const Common::Array<ZoombiniMudballShot> &shots,
							 Graphics::Surface *const (*pictures)[5])
		: GUI::Dialog(0, 0, 1, 1), _key(key), _spots(spots), _shots(shots), _pictures(pictures) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Mudball Wall: where does each mudball land?"), Graphics::kTextAlignCenter);
		const char *const axisLabels[ZoombiniMudballKey::kAxisCount] = {"Rows go by", "Columns go by", "Spots go by"};
		for (int axis = 0; axis < axisCount(); axis++) {
			_axisLabels[axis] = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(axisLabels[axis]), Graphics::kTextAlignLeft,
														  Common::U32String(), GUI::ThemeEngine::kFontStyleNormal);
			_settings[axis] = new GUI::PopUpWidget(this, 0, 0, 1, 1, Common::U32String(), kCmdKeySetting + axis);
			_settings[axis]->appendEntry(Common::String("?"), 0xFF);
			for (int setting = _spots ? 0 : 1; setting < 3; setting++)
				_settings[axis]->appendEntry(Common::String(kSettingNames[setting]), setting);
			for (int pos = 0; pos < 5; pos++) {
				GUI::PicButtonWidget *header = new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String(), kCmdKeyHeader + axis * 5 + pos);
				header->setButtonDisplay(true);
				_headers[axis][pos] = header;
			}
		}
		_spotsNote = _spots ? new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Inside each square, left to right:"), Graphics::kTextAlignLeft,
														 Common::U32String(), GUI::ThemeEngine::kFontStyleNormal) : nullptr;
		_shift = new GUI::PopUpWidget(this, 0, 0, 1, 1, Common::U32String(), kCmdKeyShift);
		_shift->appendEntry(Common::String("Every row the same"), 0);
		for (int n = 1; n <= 4; n++)
			_shift->appendEntry(Common::String::format("Each row down, the columns move %d right", n), 0x10 + n);
		if (_spots) {
			for (int n = 1; n <= 4; n++)
				_shift->appendEntry(Common::String::format("Each spot across, the rows move %d down", n), 0x20 + n);
		}
		for (int i = 0; i < kResultLineCount - 1; i++)
			_results.push_back(new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignLeft,
														 Common::U32String(), GUI::ThemeEngine::kFontStyleNormal));
		_check = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Check"), Common::U32String("Test the key on the mudballs already thrown"), kCmdKeyCheck);
		_clear = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Clear"), Common::U32String(), kCmdKeyClear);
		_close = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Close"), Common::U32String(), GUI::kCloseCmd);
	}

	void open() override {
		GUI::Dialog::open();
		showKey();
	}

	void reflowLayout() override {
		const Metrics m;
		const int cell = m.px(30);
		const int labelW = g_gui.getStringWidth("Columns go by") + 2 * m.gap;
		const int popupW = g_gui.getStringWidth("drop colour") + 3 * m.rowH;
		const int shiftW = g_gui.getStringWidth("Each row down, the columns move 4 right") + 3 * m.rowH;
		const int wallW = cell + m.gap + 5 * (cell + m.gap);
		const int innerW = MAX(MAX(2 * (labelW + popupW) + 2 * m.gap, shiftW), MAX(wallW, 3 * m.buttonW + 2 * m.gap));
		_w = 2 * m.margin + MAX(innerW, g_gui.getStringWidth("The red star with a blue drop landed in row 2, column 4, spot 3;") + m.gap);
		const int settingRows = _spots ? 2 : 1;
		const int spotsH = _spots ? m.lineH + m.gap + cell + m.gap : 0;
		_h = 2 * m.margin + m.lineH + 2 * m.gap + settingRows * (m.rowH + m.gap) + m.gap + 6 * (cell + m.gap) + spotsH
			+ m.gap + m.rowH + 2 * m.gap + (kResultLineCount - 1) * m.lineH + 2 * m.gap + m.rowH;
		centreInOverlay(_w, _h, _x, _y);
		const int innerFull = _w - 2 * m.margin;

		int y = m.margin;
		_title->setPos(m.margin, y);
		_title->setSize(innerFull, m.lineH);
		y += m.lineH + 2 * m.gap;
		for (int axis = 0; axis < axisCount(); axis++) {
			const int col = axis % 2, row = axis / 2;
			const int x = m.margin + col * (labelW + popupW + 2 * m.gap);
			const int ay = y + row * (m.rowH + m.gap);
			_axisLabels[axis]->setPos(x, ay + (m.rowH - m.lineH) / 2);
			_axisLabels[axis]->setSize(labelW, m.lineH);
			_settings[axis]->setPos(x + labelW, ay);
			_settings[axis]->setSize(popupW, m.rowH);
		}
		y += settingRows * (m.rowH + m.gap) + m.gap;
		// The wall: column headings across the top, row headings down the side.
		const int wallX = m.margin + (innerFull - wallW) / 2;
		for (int pos = 0; pos < 5; pos++) {
			_headers[ZoombiniMudballKey::kColumns][pos]->setPos(wallX + cell + m.gap + pos * (cell + m.gap), y);
			_headers[ZoombiniMudballKey::kColumns][pos]->setSize(cell, cell);
			_headers[ZoombiniMudballKey::kRows][pos]->setPos(wallX, y + (pos + 1) * (cell + m.gap));
			_headers[ZoombiniMudballKey::kRows][pos]->setSize(cell, cell);
		}
		y += 6 * (cell + m.gap);
		if (_spots) {
			_spotsNote->setPos(m.margin, y);
			_spotsNote->setSize(innerFull, m.lineH);
			y += m.lineH + m.gap;
			for (int pos = 0; pos < 5; pos++) {
				_headers[ZoombiniMudballKey::kSpots][pos]->setPos(wallX + cell + m.gap + pos * (cell + m.gap), y);
				_headers[ZoombiniMudballKey::kSpots][pos]->setSize(cell, cell);
			}
			y += cell + m.gap;
		}
		y += m.gap;
		_shift->setPos(m.margin, y);
		_shift->setSize(shiftW, m.rowH);
		y += m.rowH + 2 * m.gap;
		for (GUI::StaticTextWidget *line : _results) {
			line->setPos(m.margin, y);
			line->setSize(innerFull, m.lineH);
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
		if (kCmdKeySetting <= cmd && cmd < kCmdKeySetting + static_cast<uint32>(axisCount())) {
			const int axis = cmd - kCmdKeySetting;
			const uint32 tag = _settings[axis]->getSelectedTag();
			const int8 setting = tag < 3 ? static_cast<int8>(tag) : -1;
			if (setting != _key._setting[axis]) {
				// Headings of one setting mean nothing for another.
				_key._setting[axis] = setting;
				for (int pos = 0; pos < 5; pos++)
					_key._headers[axis][pos] = -1;
			}
			edited();
		} else if (kCmdKeyHeader <= cmd && cmd < kCmdKeyHeader + static_cast<uint32>(axisCount() * 5)) {
			editHeader((cmd - kCmdKeyHeader) / 5, (cmd - kCmdKeyHeader) % 5);
		} else if (cmd == kCmdKeyShift) {
			const uint32 tag = _shift->getSelectedTag();
			_key._shift = static_cast<ZoombiniMudballKey::Shift>(tag >> 4);
			_key._shiftAmount = static_cast<byte>(MAX<uint32>(1, tag & 0xF));
			edited();
		} else if (cmd == kCmdKeyClear) {
			_key.clear();
			edited();
		} else if (cmd == kCmdKeyCheck) {
			setResults(check());
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	int axisCount() const { return _spots ? 3 : 2; }

	void editHeader(int axis, int pos) {
		const int setting = _key._setting[axis];
		if (setting < 0) {
			Common::Array<Common::String> lines;
			lines.push_back("First choose what this way of the wall goes by.");
			setResults(lines);
			return;
		}
		ZoombiniPicturePickDialog picker(Common::String::format("Which %s?", kSettingNames[setting]), _pictures[setting],
										 kSettingValueNames[setting], 5, 0 <= _key._headers[axis][pos]);
		picker.runModal();
		const int result = picker.getResult();
		if (result == ZoombiniPicturePickDialog::kCancelled)
			return;
		if (0 <= result) {
			// A value heads one row or column only: take it from wherever else it was.
			for (int other = 0; other < 5; other++) {
				if (_key._headers[axis][other] == result)
					_key._headers[axis][other] = -1;
			}
		}
		_key._headers[axis][pos] = static_cast<int8>(result < 0 ? -1 : result);
		edited();
	}

	void edited() {
		showKey();
		setResults(Common::Array<Common::String>());
	}

	void showKey() {
		for (int axis = 0; axis < axisCount(); axis++) {
			const int setting = _key._setting[axis];
			_settings[axis]->setSelectedTag(setting < 0 ? 0xFF : setting);
			for (int pos = 0; pos < 5; pos++) {
				GUI::PicButtonWidget *header = _headers[axis][pos];
				const int value = _key._headers[axis][pos];
				Common::SharedPtr<Graphics::ManagedSurface> none;
				header->setGfx(none, GUI::kPicButtonStateEnabled);
				header->setEnabled(0 <= setting);
				if (0 <= setting && 0 <= value) {
					header->setTooltip(Common::U32String(kSettingValueNames[setting][value]));
					if (_pictures[setting][value])
						header->setGfx(_pictures[setting][value], GUI::kPicButtonStateEnabled, true);
				} else {
					header->setTooltip(Common::U32String(0 <= setting ? "Click to choose" : ""));
				}
			}
		}
		const uint32 shiftTag = _key._shift == ZoombiniMudballKey::kNoShift ? 0 : (_key._shift << 4) + _key._shiftAmount;
		_shift->setSelectedTag(shiftTag);
		g_gui.scheduleTopDialogRedraw();
	}

	void setResults(const Common::Array<Common::String> &lines) {
		for (uint i = 0; i < _results.size(); i++)
			_results[i]->setLabel(Common::U32String(i < lines.size() ? lines[i] : Common::String()));
		g_gui.scheduleTopDialogRedraw();
	}

	Common::Array<Common::String> check() const {
		Common::Array<Common::String> lines;
		if (_shots.empty()) {
			lines.push_back("No mudball has been thrown yet.");
			lines.push_back("Throw a few, then check the key against where they landed.");
			return lines;
		}
		uint placed = 0, right = 0;
		const ZoombiniMudballShot *firstWrong = nullptr;
		const ZoombiniMudballShot *firstUnplaced = nullptr;
		int firstWrongPredicted = -1;
		for (const ZoombiniMudballShot &shot : _shots) {
			const int predicted = _key.predict(shot._values, _spots);
			if (predicted < 0) {
				if (!firstUnplaced)
					firstUnplaced = &shot;
				continue;
			}
			placed++;
			if (predicted == shot._slot) {
				right++;
			} else if (!firstWrong) {
				firstWrong = &shot;
				firstWrongPredicted = predicted;
			}
		}
		if (firstWrong) {
			lines.push_back(Common::String::format("Your key places %u of the %u mudballs thrown where they landed.", right, _shots.size()));
			Common::String what = describeMudball(firstWrong->_values, _spots);
			what.setChar(toupper(what[0]), 0);
			lines.push_back(Common::String::format("%s landed in %s;", what.c_str(), describeSlot(firstWrong->_slot, _spots).c_str()));
			lines.push_back(Common::String::format("your key puts it in %s.", describeSlot(firstWrongPredicted, _spots).c_str()));
			return lines;
		}
		if (placed == 0) {
			lines.push_back("The key doesn't place any of the mudballs thrown yet.");
			lines.push_back("Choose what rows and columns go by, then fill in the headings.");
			return lines;
		}
		lines.push_back(Common::String::format("Every mudball your key places is where it landed: %u of %u.", right, _shots.size()));
		if (firstUnplaced) {
			Common::String what = describeMudball(firstUnplaced->_values, _spots);
			lines.push_back(Common::String::format("The key doesn't say yet where %s goes.", what.c_str()));
		}
		return lines;
	}

	ZoombiniMudballKey &_key;
	const bool _spots;
	const Common::Array<ZoombiniMudballShot> &_shots;
	Graphics::Surface *const (*_pictures)[5];
	GUI::StaticTextWidget *_title;
	GUI::StaticTextWidget *_axisLabels[ZoombiniMudballKey::kAxisCount] = {};
	GUI::PopUpWidget *_settings[ZoombiniMudballKey::kAxisCount] = {};
	GUI::PicButtonWidget *_headers[ZoombiniMudballKey::kAxisCount][5] = {};
	GUI::StaticTextWidget *_spotsNote;
	GUI::PopUpWidget *_shift;
	Common::Array<GUI::StaticTextWidget *> _results;
	GUI::ButtonWidget *_check;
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
	_allRequired = false;
}

bool ZoombiniCliffsRule::isEmpty() const {
	for (int i = 0; i < kSlotCount; i++) {
		if (0 <= _kinds[i])
			return false;
	}
	return true;
}

bool ZoombiniCliffsRule::sendsUpper(const ZmbTrait &trait) const {
	int filled = 0, matched = 0;
	for (int i = 0; i < kSlotCount; i++) {
		if (_kinds[i] < 0 || 3 < _kinds[i])
			continue;
		filled++;
		if (trait.getTraitValue(ZmbTrait::traitKindFromIndex(_kinds[i])) == _values[i])
			matched++;
	}
	const bool listed = _allRequired ? (0 < filled && matched == filled) : 0 < matched;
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
	Common::Array<Graphics::Surface *> icons = loadTraitIcons(vm);
	if (icons.empty()) {
		warning("puzzle notes: cannot load the trait icons from %s", ZMB_MHK_PICKER);
		return;
	}
	// The bridges as they stand now, Zoombinis and all, at 40%.
	byte palette[3 * 256];
	grabGamePalette(palette);
	Graphics::Surface *bridges[2] = {nullptr, nullptr};
	const Graphics::Surface *screen = vm->_gfx->getShapeScreen();
	if (screen) {
		const int w = kBridgesArea.width() * 2 / 5, h = kBridgesArea.height() * 2 / 5;
		const int splitY = (kBridgesSplitY - kBridgesArea.top) * 2 / 5;
		for (int i = 0; i < 2; i++) {
			bridges[i] = toRgba(*screen, kBridgesArea, palette, false, w, h);
			if (!bridges[i])
				continue;
			const Graphics::PixelFormat &format = bridges[i]->format;
			for (int y = 0; y < bridges[i]->h; y++) {
				if ((i == 0) == (y < splitY))
					continue;
				for (int x = 0; x < bridges[i]->w; x++) {
					uint8 a, r, g, b;
					format.colorToARGB(bridges[i]->getPixel(x, y), a, r, g, b);
					bridges[i]->setPixel(x, y, format.ARGBToColor(a, r / 3, g / 3, b / 3));
				}
			}
		}
	}
	{
		ZoombiniCliffsDialog dialog(icons, bridges, guess, seen, cliffsSendUpper);
		PauseToken pause = vm->pauseEngine();
		dialog.runModal();
	}
	freeSurface(bridges[0]);
	freeSurface(bridges[1]);
	freeSurfaces(icons);
}

void ZoombiniPizzaNotes::clear() {
	clearMarks();
	clearOrders();
}

void ZoombiniPizzaNotes::clearMarks() {
	for (int t = 0; t < kTrollCount; t++)
		for (int i = 0; i < kToppingCount; i++)
			_marks[t][i] = kBlank;
}

void ZoombiniPizzaNotes::clearOrders() {
	for (int t = 0; t < kTrollCount; t++)
		_orders[t] = 0;
}

ZoombiniPizzaTasting::Reaction ZoombiniPizzaTasting::react(byte order, byte meal) {
	if (meal & ~order)
		return kThrown;
	return meal == order ? kEaten : kMore;
}

void runPizzaNotesDialog(MohawkEngine_Zoombini *vm, ZoombiniPizzaNotes &notes, int trollCount,
						 const Common::Array<int> &toppings, const Common::Array<ZoombiniPizzaTasting> &tastings) {
	trollCount = CLIP(trollCount, 1, static_cast<int>(ZoombiniPizzaNotes::kTrollCount));
	byte palette[3 * 256];
	grabGamePalette(palette);

	Common::Array<Graphics::Surface *> toppingPictures(ZoombiniPizzaNotes::kToppingCount, nullptr);
	Common::Array<MohawkSurface *> frames = decodeFrames(vm->getResource(ID_TBMP, ZmbResource(ZmbResource::kPage, kToppingButtonsId)));
	for (int topping = 0; topping < ZoombiniPizzaNotes::kToppingCount; topping++) {
		const uint frame = kFirstToppingButtonFrame + 2 * topping;
		if (frame < frames.size()) {
			const Graphics::Surface *s = frames[frame]->getSurface();
			toppingPictures[topping] = toRgba(*s, Common::Rect(s->w, s->h), palette, true, s->w, s->h);
		}
	}
	for (MohawkSurface *f : frames)
		delete f;

	// The trolls stand 60-110 pixels tall; half size keeps the table on screen.
	Common::Array<Graphics::Surface *> trollPictures(ZoombiniPizzaNotes::kTrollCount, nullptr);
	for (int t = 0; t < trollCount; t++)
		trollPictures[t] = pageFrame(vm, kTrollBitmapIds[t], kTrollStandingFrame, palette, 0.5f);

	{
		ZoombiniPizzaDialog dialog(notes, trollCount, toppings, trollPictures, toppingPictures, tastings);
		PauseToken pause = vm->pauseEngine();
		dialog.runModal();
	}
	freeSurfaces(trollPictures);
	freeSurfaces(toppingPictures);
}

void ZoombiniMudballKey::clear() {
	for (int axis = 0; axis < kAxisCount; axis++) {
		_setting[axis] = -1;
		for (int pos = 0; pos < 5; pos++)
			_headers[axis][pos] = -1;
	}
	_shift = kNoShift;
	_shiftAmount = 1;
}

int ZoombiniMudballKey::predict(const int16 values[3], bool spots) const {
	int place[kAxisCount] = {0, 0, 0};
	for (int axis = 0; axis < (spots ? 3 : 2); axis++) {
		if (_setting[axis] < 0)
			return -1;
		place[axis] = -1;
		for (int pos = 0; pos < 5; pos++) {
			if (_headers[axis][pos] == values[_setting[axis]])
				place[axis] = pos;
		}
		if (place[axis] < 0)
			return -1;
	}
	// The headings describe the top row, or the first spot; the shift moves the rest.
	if (_shift == kColumnsPerRow)
		place[kColumns] = (place[kColumns] + _shiftAmount * place[kRows]) % 5;
	else if (_shift == kRowsPerSpot && spots)
		place[kRows] = (place[kRows] + _shiftAmount * place[kSpots]) % 5;
	if (spots)
		return place[kRows] * 25 + place[kColumns] * 5 + place[kSpots];
	return place[kRows] * 5 + place[kColumns];
}

void runMudballKeyDialog(MohawkEngine_Zoombini *vm, ZoombiniMudballKey &key, bool spots,
						 const Common::Array<ZoombiniMudballShot> &shots) {
	byte palette[3 * 256];
	grabGamePalette(palette);
	Graphics::Surface *pictures[3][5] = {};
	Common::Array<MohawkSurface *> frames = decodeFrames(vm->getResource(ID_TBMP, ZmbResource(ZmbResource::kPage, kMudballButtonsId)));
	for (int setting = 0; setting < 3; setting++) {
		for (int value = 0; value < 5; value++) {
			const uint frame = kSettingFirstFrame[setting] + 2 * value;
			if (frame < frames.size()) {
				const Graphics::Surface *s = frames[frame]->getSurface();
				pictures[setting][value] = toRgba(*s, Common::Rect(s->w, s->h), palette, true, s->w * 3 / 5, s->h * 3 / 5);
			}
		}
	}
	for (MohawkSurface *f : frames)
		delete f;
	{
		ZoombiniMudballKeyDialog dialog(key, spots, shots, pictures);
		PauseToken pause = vm->pauseEngine();
		dialog.runModal();
	}
	for (int setting = 0; setting < 3; setting++)
		for (int value = 0; value < 5; value++)
			freeSurface(pictures[setting][value]);
}

} // End of namespace Mohawk
