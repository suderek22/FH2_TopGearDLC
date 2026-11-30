#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace TrackBrowser {
using Translate = const char* (*)(const char*, const char*);
inline const char* English(const char*, const char* text) { return text; }
inline std::string Format(std::string text, const std::string& value) {
    const auto at = text.find("{0}");
    if (at != std::string::npos) text.replace(at, 3, value);
    return text;
}
struct Item {
    int id = 0;
    std::string name, author, version, repository, updateStatus, reason, poster, logo;
    bool playable = false;
};
inline std::string Escape(const std::string& value) {
    std::string result;
    for (size_t i = 0; i < value.size(); ++i) {
        const auto c = static_cast<unsigned char>(value[i]);
        if (c >= 0x80) {
            // The game reads custom XAML as ASCII and resolves hex references.
            const int trailing = c >= 0xf0 && c <= 0xf4 ? 3 :
                c >= 0xe0 && c <= 0xef ? 2 : c >= 0xc2 && c <= 0xdf ? 1 : 0;
            unsigned code = c & (0x7f >> (trailing + 1));
            int consumed = 0;
            while (consumed < trailing && i + 1 < value.size() &&
                   (static_cast<unsigned char>(value[i + 1]) & 0xc0) == 0x80) {
                code = (code << 6) | (static_cast<unsigned char>(value[++i]) & 0x3f);
                ++consumed;
            }
            if (trailing && consumed == trailing && code <= 0xffff && code >= (trailing == 1 ? 0x80u : 0x800u) &&
                !(code >= 0xd800 && code <= 0xdfff) && code < 0xfffe) {
                char reference[10];
                std::snprintf(reference, sizeof reference, "&#x%x;", code);
                result += reference;
            } else {
                result += '?';
            }
            continue;
        }
        switch (c) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        case '\'': result += "&apos;"; break;
        default: if (c >= 32) result += static_cast<char>(c);
        }
    }
    return result;
}
inline void Order(std::vector<Item>& items) {
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        if (a.id == 549 || b.id == 549) return a.id == 549 && b.id != 549;
        if (a.name != b.name) return a.name < b.name;
        return a.id < b.id;
    });
}
inline std::string Visible(int slot, int value) {
    return " Visibility=\"{Binding FH2Mod_Slot_" + std::to_string(slot) + "_Is_" +
        std::to_string(value) + ", Converter={StaticResource FH2Mod_ShowIf}}\"";
}
inline std::string Text(const std::string& value, int size = 25) {
    return "<local:FZTextBlock Style=\"{StaticResource A_Style_FZTextBlock_Body_Tight}\" "
        "TextWrapping=\"Wrap\" Text=\"" + Escape(value) + "\" FontSize=\"" +
        std::to_string(size) + "\" Color=\"{StaticResource A_Color_White}\" Margin=\"0,0,0,12\" />";
}
inline std::string Image(const std::string& path, int width, int height, Translate tr) {
    if (path.empty()) return Text(tr("artwork", "Artwork not supplied"));
    return "<local:FZMaterial Stretch=\"Uniform\" ImageSource=\"" + Escape(path) + "\" Width=\"" +
        std::to_string(width) + "\" Height=\"" + std::to_string(height) + "\" />";
}
inline std::string Resources() {
    return
        "<Style x:Key=\"TrackLoader_Thumbnail\" TargetType=\"{x:Type ListBoxItem}\">"
        "<Setter Property=\"Margin\" Value=\"4\" />"
        "<Setter Property=\"Template\"><Setter.Value><ControlTemplate TargetType=\"{x:Type ListBoxItem}\">"
        "<Border x:Name=\"Frame\" BorderThickness=\"0,0,0,8\" BorderBrush=\"#FF444444\" Background=\"#EE171717\" Padding=\"10\">"
        "<ContentPresenter /></Border><ControlTemplate.Triggers>"
        "<Trigger Property=\"IsSelected\" Value=\"True\"><Setter TargetName=\"Frame\" Property=\"BorderBrush\" Value=\"#FFFF541C\" /></Trigger>"
        "</ControlTemplate.Triggers></ControlTemplate></Setter.Value></Setter></Style>";
}
inline std::string Help(Translate tr = English) {
    const std::string buttons =
        std::string(" Style=\"{StaticResource A_Style_ContentControl_DefaultButtonBar}\"") +
        " local:ControllerButtonPanel.ADescription=\"" + Escape(tr("travel", "Travel")) +
        "\" local:ControllerButtonPanel.BDescription=\"{local:Loc HelpButtons.IDS_Back}\""
        " local:ControllerButtonPanel.DPadHorizontalDescription=\"" + Escape(tr("choose", "Choose track")) +
        "\" local:ControllerButtonPanel.LBumperDescription=\"" + Escape(tr("prev", "Previous track")) +
        "\" local:ControllerButtonPanel.RBumperDescription=\"" + Escape(tr("next", "Next track")) + "\"";
    return "<ContentControl" + Visible(1, 0) + buttons + " />"
        "<ContentControl" + Visible(1, 1) + buttons +
        " local:ControllerButtonPanel.YDescription=\"" + Escape(tr("airport", "Return to mainland Airport")) + "\" />";
}
inline std::string Content(const std::vector<Item>& items, Translate tr = English) {
    std::string result =
        "<Grid Width=\"1500\" Height=\"800\" HorizontalAlignment=\"Center\">"
        "<Border HorizontalAlignment=\"Left\" VerticalAlignment=\"Top\" Width=\"205\" Height=\"76\" Background=\"#FFFFFF33\">"
        "<local:FZTextBlock Text=\"" + Escape(tr("title", "Tracks")) + "\" FontSize=\"42\" FontWeight=\"Bold\" Color=\"#FF171717\""
        " HorizontalAlignment=\"Center\" VerticalAlignment=\"Center\" />"
        "</Border><Grid Height=\"710\" VerticalAlignment=\"Bottom\">";
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        result += "<Grid" + Visible(0, static_cast<int>(i)) + " VerticalAlignment=\"Top\" Height=\"385\">"
            "<Border HorizontalAlignment=\"Left\" Width=\"980\" Height=\"385\" Background=\"#EE171717\">" +
            Image(item.poster, 980, 365, tr) + "</Border>"
            "<Border HorizontalAlignment=\"Right\" Width=\"500\" Height=\"385\" Background=\"#EE171717\" Padding=\"22,16\">"
            "<StackPanel>" +
            Text(item.name, 35) + Text(Format(tr("id", "Track {0}"), std::to_string(item.id))) +
            Text(Format(tr("author", "Author: {0}"), item.author.empty() ? tr("unknown", "Not specified") : item.author)) +
            Text(Format(tr("version", "Version: {0}"), item.id == 549 ? tr("native", "Native DLC") :
                item.version.empty() ? tr("unknown", "Not specified") : item.version)) +
            Text(item.updateStatus.empty() ?
                (item.repository.empty() ? tr("no_repo", "Updates: no GitHub repository supplied") :
                    tr("not_checked", "Updates: not checked")) :
                item.updateStatus) +
            Text(item.playable ? tr("available", "Available for travel") :
                item.reason.empty() ? tr("unavailable", "Track unavailable") : item.reason, 21) +
            "</StackPanel></Border></Grid>";
    }
    result += "<local:CommonListBox Margin=\"0,395,0,80\" "
        "SelectedIndex=\"{Binding FH2Mod_Slot_0, Mode=TwoWay}\" "
        "KeyboardNavigation.DirectionalNavigation=\"Contained\" "
        "ScrollViewer.HorizontalScrollBarVisibility=\"Hidden\" ScrollViewer.VerticalScrollBarVisibility=\"Disabled\" "
        "ItemContainerStyle=\"{StaticResource TrackLoader_Thumbnail}\">"
        "<local:CommonListBox.ItemsPanel><ItemsPanelTemplate><StackPanel Orientation=\"Horizontal\" />"
        "</ItemsPanelTemplate></local:CommonListBox.ItemsPanel>";
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        result += std::string("<ListBoxItem") + (i == 0 ? " x:Name=\"FirstItem\"" : "") +
            "><StackPanel Width=\"250\">" + Image(item.logo, 240, 148, tr) +
            Text(item.name, 21) + "</StackPanel></ListBoxItem>";
    }
    result += "</local:CommonListBox><StackPanel VerticalAlignment=\"Bottom\">"
        "<Border Background=\"#EE171717\" Padding=\"14,8\"" + Visible(2, 1) + ">" +
        Text(tr("queued", "Travel queued. Resuming driving automatically."), 21) + "</Border>"
        "<Border Background=\"#EE171717\" Padding=\"14,8\"" + Visible(2, 2) + ">" +
        Text(tr("refused", "Travel unavailable. Return to Airport first or wait for free roam."), 21) + "</Border>"
        "<Border Background=\"#EE171717\" Padding=\"14,8\"" + Visible(2, 3) + ">" +
        Text(tr("unavailable", "Track unavailable"), 21) + "</Border>"
        "</StackPanel></Grid></Grid>";
    return result;
}
}
