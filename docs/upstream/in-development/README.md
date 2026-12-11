# Patches as first sent, before QNX merged the samples

These two patches are the ones linked from our review of QNX's pull request #1 and from issue #9. They apply to the code as it was before QNX merged the PCA9685 sample (#1, at `bec0353`) and the motor HAT library (#10; branch `adafruit-motorkit` at `3d53756`).

The current versions, against QNX's merged code, are in the folder above:

- [`../0005-pca9685-follow-up.patch`](../0005-pca9685-follow-up.patch): pull request [#11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11), one commit per fix.
- [`../0006-motor-kit-backward-steps.patch`](../0006-motor-kit-backward-steps.patch): pull request [#12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12). The other half of the old 0006, `abs()` in the reverse throttle, is in QNX's merged library.
