#pragma once
#include "core.hpp"
#include <iosfwd>

// Physical parcel state owns each SKU until explicit transfer to inventory or installation.
void parcelsReset();
bool parcelsOrder(int sku);
int parcelsDeliveredCount(int sku);
int parcelsPhysicalCount(int sku);
int parcelHeldSku();
bool parcelConsumeHeld(int sku);
bool parcelTrySpawnHeld(int sku);
bool parcelSpawnLoose(int sku, Vector3 pos);
bool parcelTakeNear(int sku, Vector3 pos, float reach);
bool parcelsInput();
void parcelsTick(float dt);
void parcelsDrawWorld();
void parcelsDrawHud();
void parcelsWrite(std::ostream &out);
bool parcelsRead(const std::string &line);
// Core actions also used by deterministic tests; targets still obey aim/range.
bool parcelOpenAimed();
bool parcelPickAimed();
bool parcelStowHeld();
bool parcelDropHeld();
bool parcelPositionForSku(int sku, bool boxed, Vector3 &pos);
int parcelsTests();
struct ParcelLooseView {
    int id, sku;
    Vector3 pos;
    Vector3 size;
};
std::vector<ParcelLooseView> parcelLooseViews();
bool parcelPickLoose(int id);
bool parcelDropHeldAt(Vector3 pos);

Vector3 parcelSkuSize(int sku);
