/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#if !defined Q_OS_WIN && !defined Q_OS_MAC

#include "rabbit/settings_menu/sections/rabbit_linux.h"

#include <rpl/rpl.h>
#include "core/application.h"
#include "ui/boxes/confirm_box.h"
#include "rabbit/lang/rabbit_lang.h"
#include "rabbit/settings/rabbit_settings.h"
#include "rabbit/settings_menu/rabbit_settings_menu.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "lang/lang_keys.h"

namespace Settings {
namespace {

using namespace Builder;

void BuildRabbitLinux(SectionBuilder &builder) {
	if (const auto xcbButton = builder.addButton({
		.id = u"rabbit/linux/force_xcb"_q,
		.title = rktr(u"rtg_linux_force_xcb"_q),
		.st = &st::settingsButton,
		.icon = { &st::menuIconNewWindow },
		.toggled = rpl::single(RabbitSettings::linuxForceXcb()),
		.keywords = { u"xcb"_q, u"x11"_q, u"wayland"_q, u"notifications"_q },
	})) {
		const auto controller = builder.controller();
		xcbButton->toggledValue()
			| rpl::filter([=](bool enabled) {
				return enabled != RabbitSettings::linuxForceXcb();
			})
			| rpl::on_next([=](bool enabled) {
				RabbitSettings::setLinuxForceXcb(enabled);
				controller->show(Ui::MakeConfirmBox({
					.text = tr::lng_settings_need_restart(),
					.confirmed = [] { Core::Restart(); },
					.confirmText = tr::lng_settings_restart_now(),
				}));
			}, xcbButton->lifetime());
	}
	builder.addSkip();
	builder.addDividerText(rktr(u"rtg_linux_force_xcb_about"_q));
}

const auto kMeta = BuildHelper({
	.id = RabbitLinux::Id(),
	.parentId = Rabbit::Id(),
	.title = rktr_phrase(u"rtg_settings_linux"_q),
	.icon = &st::menuIconSettings,
}, [](SectionBuilder &builder) {
	BuildRabbitLinux(builder);
});

const SectionBuildMethod kRabbitLinuxSection = kMeta.build;

} // namespace

rpl::producer<QString> RabbitLinux::title() {
	return rktr(u"rtg_settings_linux"_q);
}

RabbitLinux::RabbitLinux(
	QWidget *parent,
	not_null<Window::SessionController *> controller)
	: Section(parent, controller) {
	setupContent();
}

void RabbitLinux::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kRabbitLinuxSection);
	Ui::ResizeFitChild(this, content);
}

} // namespace Settings

#endif // !defined Q_OS_WIN && !defined Q_OS_MAC
