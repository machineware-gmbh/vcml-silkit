/******************************************************************************
 *                                                                            *
 * Copyright (C) 2026 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 * This work is licensed under the terms described in the LICENSE file found  *
 * in the root directory of this source tree.                                 *
 *                                                                            *
 ******************************************************************************/

#include "testing.h"

MATCHER_P(gpio_match_socket, socket, "Matches a gpio socket") {
    return &arg == socket;
}

MATCHER_P2(gpio_match_payload, state, vector, "Matches a gpio payload") {
    return arg.state == state && arg.vector == (gpio_vector)vector;
}

class test_bench : public test_base
{
public:
    vcml::silkit::participant part;

    vcml::silkit::service_gpio service;

    gpio_initiator_socket gpio_tx;
    gpio_target_socket gpio_rx;

    bool first() const { return part.name.get() == "vcml_participant0"; }

    test_bench(const sc_module_name& nm):
        test_base(nm),
        part("participant"),
        service(mkstr("service_gpio_%s", part.name.get().c_str()).c_str(),
                part),
        gpio_tx("gpio_tx"),
        gpio_rx("gpio_rx") {
        gpio_bind(*this, "gpio_tx", service, "gpio_in", first() ? 0 : 1);
        gpio_bind(service, "gpio_out", first() ? 1 : 0, *this, "gpio_rx");

        SC_HAS_PROCESS(test_bench);
        SC_THREAD(tick);

        EXPECT_STREQ(service.kind(), "vcml::silkit::service_gpio");
        EXPECT_EQ(service.topic_name(3), "vcml_default_gpio_3");
    }

    MOCK_METHOD(void, gpio_received,
                (const gpio_target_socket&, gpio_payload&));

    virtual void gpio_transport(const gpio_target_socket& socket,
                                gpio_payload& tx) override {
        if (&socket == &gpio_rx)
            gpio_received(socket, tx);
        else
            test_base::gpio_transport(socket, tx);
    }

    void tick() {
        while (true)
            wait(SC_ZERO_TIME);
    }

    void expect(sc_event& ev, bool state, gpio_vector vector) {
        EXPECT_CALL(*this, gpio_received(gpio_match_socket(&gpio_rx),
                                         gpio_match_payload(state, vector)))
            .WillOnce([&] { ev.notify(); });
    }

    void expect_and_wait(bool state, gpio_vector vector) {
        sc_event ev;
        expect(ev, state, vector);
        wait(ev);
        EXPECT_EQ(gpio_rx.read(vector), state);
    }

    virtual void run_test() override {
        wait(SC_ZERO_TIME);

        if (first()) {
            // in autonomous mode wait for everyone to get ready
            mwr::sleep(1);

            gpio_tx.raise();
            expect_and_wait(true, GPIO_NO_VECTOR);

            gpio_tx.lower();
            expect_and_wait(false, GPIO_NO_VECTOR);

            gpio_tx.raise(42);
            expect_and_wait(true, 42);
        } else {
            expect_and_wait(true, GPIO_NO_VECTOR);
            gpio_tx.raise();

            expect_and_wait(false, GPIO_NO_VECTOR);
            gpio_tx.lower();

            expect_and_wait(true, 42);
            gpio_tx.raise(42);
        }

        // wait for everyone to finish
        mwr::sleep(1);
    }
};

TEST(participant, simulate) {
    test_bench bench("system");
    sc_core::sc_start();
}
