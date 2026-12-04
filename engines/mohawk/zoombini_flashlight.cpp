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

#include "mohawk/bitmap.h"
#include "mohawk/graphics.h"
#include "mohawk/resource.h"
#include "mohawk/zoombini.h"
#include "mohawk/zoombini_flashlight.h"
#include "mohawk/zoombini_resource.h"
#include "mohawk/zoombini_state.h"

namespace Mohawk {

bool ZoombiniFlashlight::matches(const ZmbTrait &trait) const {
	switch (_kind) {
	case ZmbTrait::kTraitHair:
		return trait._hair == _value;
	case ZmbTrait::kTraitEyes:
		return trait._eyes == _value;
	case ZmbTrait::kTraitNose:
		return trait._nose == _value;
	case ZmbTrait::kTraitFeet:
		return trait._feet == _value;
	default:
		return false;
	}
}

void ZoombiniFlashlight::set(int8 kind, byte value) {
	if (kind < 0 || 3 < kind || value < 1 || 5 < value) {
		_kind = -1;
		_value = 0;
		return;
	}
	_kind = kind;
	_value = value;
}

namespace {

// The Zoombini maker's trait buttons: PICKER.MHK tBMP 4400 holds, for each
// kind in trait order and each value 1-5, a plain icon and then a selected one.
constexpr uint16 kPickerIconsId = 4400;
constexpr uint16 kPickerPaletteId = 4000;
constexpr int kIconCount = 40;

const char *const kValueNames[4][5] = {
	{"Spiky hair", "Ponytail", "Flat top", "Bald", "Green cap"},
	{"Two eyes", "One eye", "Sleepy eyes", "Glasses", "Sunglasses"},
	{"Green nose", "Orange nose", "Red nose", "Purple nose", "Blue nose"},
	{"Sneakers", "Roller skates", "Spring", "Wheels", "Propeller"},
};

enum {
	kCmdPick = 'FL00', // + kind * 5 + value - 1
	kCmdOff = 'FLOF',
};

/** Load the 40 icons in the overlay's format; empty if the archive is missing. */
Common::Array<Graphics::Surface *> loadPickerIcons(MohawkEngine_Zoombini *vm) {
	Common::Array<Graphics::Surface *> icons;
	MohawkArchive archive;
	if (!archive.openFile(Common::Path(vm->getArchiveRoot()).append(ZMB_MHK_PICKER)))
		return icons;

	// Entries the page palette does not set are the ones shared by every page.
	byte palette[3 * 256];
	g_system->getPaletteManager()->grabPalette(palette, 0, 256);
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

	Common::SeekableReadStream *bitmap = archive.getResource(ID_TBMP, kPickerIconsId);
	if (!bitmap)
		return icons;
	MohawkBitmap decoder;
	Common::Array<MohawkSurface *> frames = decoder.decodeImages(bitmap);
	if (frames.size() == kIconCount) {
		for (MohawkSurface *frame : frames)
			icons.push_back(frame->getSurface()->convertTo(g_system->getOverlayFormat(), palette));
	}
	for (MohawkSurface *frame : frames)
		delete frame;
	return icons;
}

class ZoombiniFlashlightDialog : public GUI::Dialog {
public:
	ZoombiniFlashlightDialog(const Common::Array<Graphics::Surface *> &icons, int8 kind, byte value)
		: GUI::Dialog(0, 0, 1, 1), _icons(icons), _kind(kind), _value(value) {
		_title = new GUI::StaticTextWidget(this, 0, 0, 1, 1, Common::U32String("Flashlight: light up every Zoombini with..."), Graphics::kTextAlignCenter);
		for (int k = 0; k < 4; k++) {
			for (int v = 1; v <= 5; v++) {
				const int idx = k * 5 + v - 1;
				_buttons.push_back(new GUI::PicButtonWidget(this, 0, 0, 1, 1, false, Common::U32String(kValueNames[k][v - 1]), kCmdPick + idx));
			}
		}
		_iconW = icons[0]->w;
		_iconH = icons[0]->h;
		_off = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Off"), Common::U32String(), kCmdOff);
		_close = new GUI::ButtonWidget(this, 0, 0, 1, 1, Common::U32String("Close"), Common::U32String(), GUI::kCloseCmd);
	}

	int8 getKind() const { return _kind; }
	byte getValue() const { return _value; }

	void open() override {
		GUI::Dialog::open();
		// A button keeps an image only while its dialog is visible.
		for (uint idx = 0; idx < _buttons.size(); idx++) {
			const bool chosen = static_cast<int>(idx) == _kind * 5 + _value - 1;
			_buttons[idx]->setGfx(_icons[2 * idx + (chosen ? 1 : 0)], GUI::kPicButtonStateEnabled);
			_buttons[idx]->setGfx(_icons[2 * idx + 1], GUI::kPicButtonHighlight);
			_buttons[idx]->setGfx(_icons[2 * idx + 1], GUI::kPicButtonStatePressed);
		}
	}

	void reflowLayout() override {
		const float scale = g_gui.getScaleFactor();
		const int iconW = static_cast<int>(_iconW * scale), iconH = static_cast<int>(_iconH * scale);
		const int gap = MAX(2, static_cast<int>(6 * scale));
		const int margin = MAX(4, static_cast<int>(10 * scale));
		const int titleH = g_gui.getFontHeight();
		const int buttonH = MAX(g_gui.xmlEval()->getVar("Globals.Button.Height", 0), titleH + static_cast<int>(6 * scale));
		const int buttonW = MAX(g_gui.xmlEval()->getVar("Globals.Button.Width", 0), static_cast<int>(80 * scale));
		const int gridW = 5 * iconW + 4 * gap;
		_w = 2 * margin + gridW;
		_h = 2 * margin + titleH + gap + 4 * iconH + 3 * gap + 2 * gap + buttonH;
		const Common::Rect safeArea = g_system->getSafeOverlayArea();
		_x = safeArea.left + (safeArea.width() - _w) / 2;
		_y = safeArea.top + (safeArea.height() - _h) / 2;

		_title->setPos(margin, margin);
		_title->setSize(gridW, titleH);
		const int gridY = margin + titleH + gap;
		for (uint i = 0; i < _buttons.size(); i++) {
			_buttons[i]->setPos(margin + (i % 5) * (iconW + gap), gridY + (i / 5) * (iconH + gap));
			_buttons[i]->setSize(iconW, iconH);
		}
		const int footerY = _h - margin - buttonH;
		_off->setPos(margin, footerY);
		_off->setSize(buttonW, buttonH);
		_close->setPos(_w - margin - buttonW, footerY);
		_close->setSize(buttonW, buttonH);
		GUI::Dialog::reflowLayout();
	}

	void handleCommand(GUI::CommandSender *sender, uint32 cmd, uint32 data) override {
		if (kCmdPick <= cmd && cmd < kCmdPick + 20) {
			const int idx = cmd - kCmdPick;
			_kind = idx / 5;
			_value = idx % 5 + 1;
			close();
		} else if (cmd == kCmdOff) {
			_kind = -1;
			_value = 0;
			close();
		} else {
			GUI::Dialog::handleCommand(sender, cmd, data);
		}
	}

private:
	const Common::Array<Graphics::Surface *> &_icons;
	GUI::StaticTextWidget *_title;
	Common::Array<GUI::PicButtonWidget *> _buttons;
	GUI::ButtonWidget *_off;
	GUI::ButtonWidget *_close;
	int _iconW = 1, _iconH = 1;
	int8 _kind;
	byte _value;
};

} // End of anonymous namespace

bool ZoombiniFlashlight::runPicker(MohawkEngine_Zoombini *vm) {
	Common::Array<Graphics::Surface *> icons = loadPickerIcons(vm);
	if (icons.empty()) {
		warning("flashlight: cannot load the trait icons from %s", ZMB_MHK_PICKER);
		return false;
	}
	const int8 oldKind = _kind;
	const byte oldValue = _value;
	{
		ZoombiniFlashlightDialog dialog(icons, _kind, _value);
		PauseToken pause = vm->pauseEngine();
		dialog.runModal();
		set(dialog.getKind(), dialog.getValue());
	}
	for (Graphics::Surface *icon : icons) {
		icon->free();
		delete icon;
	}
	return _kind != oldKind || _value != oldValue;
}

} // End of namespace Mohawk
