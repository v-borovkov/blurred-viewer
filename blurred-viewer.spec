Name:           blurred-viewer
Version:        0.1.0
Release:        1%{?dist}
Summary:        Lightweight translucent superellipse image viewer for Wayland
License:        GPL-3.0-or-later
URL:            https://github.com
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  make
BuildRequires:  pkgconfig
BuildRequires:  pkgconfig(gtk4)
BuildRequires:  pkgconfig(gio-2.0)

%description
A lightweight C/GTK4 image viewer featuring custom-drawn asymmetric superellipse
geometry, frosted Wayland/Wayfire blur integration, smooth cursor-anchored zoom,
and directory playlist navigation.

%prep
%setup -q

%build
%make_build PREFIX=%{_prefix}

%install
%make_install PREFIX=%{_prefix}

%files
%{_datadir}/icons/hicolor/scalable/apps/blurred_viewer.svg
%{_bindir}/blurred_viewer
%{_datadir}/blurred_viewer/
%{_datadir}/applications/blurred_viewer.desktop

%changelog
* Tue Nov 24 2026 Blurred Desktop Suite <dev@blurred-desktop> - 0.1.0-1
- Initial RPM release for openSUSE Tumbleweed
