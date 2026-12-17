# OpenSense patches to Linuwu-Sense

Add one unified diff per change to upstream `src/linuwu_sense.c` in this directory. List each patch path in `linuwu_patches` in [meson.build](../../../meson.build), in application order.

Credit Enthony Araujo for the OpenSense changes in the patch header and commit. Include a dated notice of the modification in the C source. Keep the original copyright and license notices. Distribute the patch series, pinned upstream source, and build instructions with the package sources.

Meson applies the series to a build copy whenever the pinned submodule is available. Native packages require it via `-Dpackage_driver=true`. A patch that fails to apply stops the build. The upstream submodule stays on its pinned revision. DKMS builds `opensense.ko` from the resulting `src/opensense.c` under the name `opensense-driver`.
