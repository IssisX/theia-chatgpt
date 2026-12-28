# Impact Forge — independent giant-impact simulator

Fresh implementation, authored against the owner's December 28, 2026 brief. No previous simulator source, assets or UI is included. Android application ID: com.issisx.impactforge. The previously configured private signing secret is used only for signing.

## First milestone
A Vulkan 1.3 storage-buffer particle solver, deterministic two-body initial conditions, direct all-pairs SPH density and symmetric pressure/gravity forces, kick-drift-kick integration, artificial viscosity and shock heating. Native Vulkan particle drawing with a floating-point depth/material attachment, screen-space continuous surface reconstruction and filmic tone mapping, centered camera, calculated point-mass approach guide, native Compose controls and exportable live measurements. The first particle count is deliberately small.

This is an **experimental numerical baseline**, not a validated lunar-formation model. It uses an idealized gamma=2 pressure law and pressure-supported Lane-Emden initial planets, not measured iron/rock EOS. No measured moon outcomes, tree gravity, capped spatial neighbors, adaptive thermal scaling, clump or orbital identification, true HDR display, three-dimensional terrain reconstruction, replay or persistent background runs are claimed. Direct all-pairs work does not scale to 250,000. These are outstanding requirements, not hidden switches. Phone operation is unverified.

The workflow builds the same shaders for host tests and Android. It requires synchronization validation, a GPU-assisted validation pass and a separate arithmetic-perturbation pass before signing. The perturbation pass is a stress approximation, not a guarantee of all device rounding modes. Host tests poison solver output buffers, check finite initialized output, exact mass and approximate energy/momentum conservation, 27 approach-vector and initial geometry cases, pre-impact shape retention and a longer encounter with measured shock heating. The same graphics pipeline runs in host picture tests across wide, tall and Fold-shaped frames, checking silhouette geometry and distinct views. Host results cannot prove the phone's swapchain or graphics driver.

Only the signed artifact is intended for installation. A working APK must be confirmed on the Fold 6 before claiming phone support.
