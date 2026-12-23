# Aroma Pay

A modern checkout demo built from AromaUI cards, buttons, labels, and a modal
bottom sheet. On supported Android devices, Aroma's Android biometrics API
opens the system biometric prompt. A successful biometric check is not a
payment authorization. With a configured backend, checkout stays pending until
the authorizer approves the order. Without one, Android reports that no payment
was authorized; desktop confirmation is only a local demo simulation.

Android verifies biometric input locally and the app receives only the
authentication result. The demo uses synthetic payment-method IDs and does not
process a real payment or charge a card.

## Backend integration

Include `src/payment_backend.h` and call `aroma_payment_set_authorizer()`
before the checkout starts. The authorizer receives the order, amount,
currency, and selected method ID, then completes the request with an approval
or rejection. Complete callbacks on the UI thread. Replace the sample method
IDs with IDs issued by your own payment service; never treat the displayed
sample card details as payment credentials.

Build and run on Linux with:

```bash
../../bin/aroma build linux
../../bin/aroma run linux
```

Build and run on Android with:

```bash
../../bin/aroma build android
../../bin/aroma run android
```
