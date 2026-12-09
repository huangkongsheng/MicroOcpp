// matth-x/MicroOcpp
// Copyright Matthias Akstaller 2019 - 2024
// MIT License

#include <MicroOcpp.h>
#include <MicroOcpp/Core/Connection.h>
#include <MicroOcpp/Core/Context.h>
#include <MicroOcpp/Model/Model.h>
#include <MicroOcpp/Model/Transactions/TransactionStore.h>
#include <MicroOcpp/Core/Configuration.h>
#include <MicroOcpp/Operations/BootNotification.h>
#include <MicroOcpp/Operations/StatusNotification.h>
#include <MicroOcpp/Debug.h>
#include <catch2/catch.hpp>
#include "./helpers/testHelper.h"

using namespace MicroOcpp;


TEST_CASE( "Transaction safety" ) {
    printf("\nRun %s\n",  "Transaction safety");

    //initialize Context with dummy socket
    LoopbackConnection loopback;
    mocpp_initialize(loopback);

    mocpp_set_timer(custom_timer_cb);

    declareConfiguration<int>("ConnectionTimeOut", 30)->setInt(30);

    SECTION("Basic transaction") {
        MO_DBG_DEBUG("Basic transaction");
        loop();
        startTransaction("mIdTag");
        loop();
        REQUIRE(ocppPermitsCharge());
        stopTransaction();
        loop();
        REQUIRE(!ocppPermitsCharge());

        mocpp_deinitialize();
    }

    SECTION("Managed transaction") {
        MO_DBG_DEBUG("Managed transaction");
        loop();
        setConnectorPluggedInput([] () {return true;});
        beginTransaction("mIdTag");
        loop();
        REQUIRE(ocppPermitsCharge());
        endTransaction();
        loop();
        REQUIRE(!ocppPermitsCharge());
        
        mocpp_deinitialize();
    }

    SECTION("Reset during transaction 01 - interrupt initiation") {
        MO_DBG_DEBUG("Reset during transaction 01 - interrupt initiation");
        setConnectorPluggedInput([] () {return false;});
        loop();
        beginTransaction("mIdTag");
        loop();
        mocpp_deinitialize(); //reset and jump to next section
    }

    SECTION("Reset during transaction 02 - interrupt initiation second time") {
        MO_DBG_DEBUG("Reset during transaction 02 - interrupt initiation second time");
        setConnectorPluggedInput([] () {return false;});
        loop();
        REQUIRE(!ocppPermitsCharge());
        mocpp_deinitialize();
    }

    SECTION("Reset during transaction 03 - interrupt running tx") {
        MO_DBG_DEBUG("Reset during transaction 03 - interrupt running tx");
        setConnectorPluggedInput([] () {return true;});
        loop();
        REQUIRE(ocppPermitsCharge());
        mocpp_deinitialize();
    }

    SECTION("Reset during transaction 04 - interrupt stopping tx") {
        MO_DBG_DEBUG("Reset during transaction 04 - interrupt stopping tx");
        setConnectorPluggedInput([] () {return true;});
        loop();
        REQUIRE(ocppPermitsCharge());
        endTransaction();
        mocpp_deinitialize();
    }

    SECTION("Reset during transaction 06 - check tx finished") {
        MO_DBG_DEBUG("Reset during transaction 06 - check tx finished");
        setConnectorPluggedInput([] () {return true;});
        loop();
        REQUIRE(!ocppPermitsCharge());
        mocpp_deinitialize();
    }

    SECTION("Blank placeholder 01 - reset during tx creation") {
        MO_DBG_DEBUG("Blank placeholder 01");
        loop();

        //reproduce issue #455: createTransaction() commits the empty tx object
        //to flash before the caller fills it in (idTag, start opNr). A device
        //reset in between leaves a tx file that loads back on the next boot
        auto store = getOcppContext()->getModel().getTransactionStore();

        //place the placeholder behind all txs on flash, like the crash window does
        unsigned int txr = 0;
        while (txr < MO_TXRECORD_SIZE && store->getTransaction(1, txr) != nullptr) {
            txr++;
        }
        REQUIRE( txr < MO_TXRECORD_SIZE ); //store not full
        REQUIRE( store->createTransaction(1, txr) != nullptr ); //connectorId 1 = OCPP_ID_OF_CONNECTOR

        mocpp_deinitialize(); //reset before the placeholder gets populated
    }

    SECTION("Blank placeholder 02 - recovery") {
        MO_DBG_DEBUG("Blank placeholder 02");

        setConnectorPluggedInput([] () {return true;});
        loop();
        REQUIRE(!ocppPermitsCharge());

        beginTransaction("mIdTag");
        loop();
        REQUIRE(ocppPermitsCharge()); //connector unblocked after the reset

        endTransaction();
        loop();
        REQUIRE(!ocppPermitsCharge());

        mocpp_deinitialize();
    }

}
