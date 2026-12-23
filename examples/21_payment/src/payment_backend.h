#ifndef AROMA_PAYMENT_BACKEND_H
#define AROMA_PAYMENT_BACKEND_H

#include <stdbool.h>

typedef void (*AromaPaymentAuthorizationComplete)(
    void *user_data, bool authorized, const char *message);

typedef void (*AromaPaymentAuthorize)(
    void *backend_context, const char *order_id, const char *merchant,
    const char *amount, const char *currency, const char *payment_method_id,
    AromaPaymentAuthorizationComplete complete, void *completion_context);

/* Register before presenting checkout. Complete requests on the UI thread.
   Local biometric success is not payment authorization; the backend must
   independently validate the user and transaction with its payment provider.
   The example supplies synthetic payment-method IDs; replace them with
   identifiers owned and issued by the integrating backend. */
void aroma_payment_set_authorizer(AromaPaymentAuthorize authorize,
                                  void *backend_context);

#endif
