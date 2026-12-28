#include "register.h"

#include "Parts.h"

namespace mr
{
namespace texture
{
void addRentalTape (Registry&);
void addThinStream (Registry&);
void addRestlessShoal (Registry&);
void addTwinDecks (Registry&);
void addSqueezedCylinder (Registry&);
void addDustyGroove (Registry&);
void addWarpedSide (Registry&);
void addSeasickEcho (Registry&);
void addParlorHorn (Registry&);
void addLittleFourTrack (Registry&);
void addCuriosityCabinet (Registry&);
void addLostProperty (Registry&);
} // namespace texture

void registerTexture (Registry& r)
{
    texture::addRentalTape (r);
    texture::addThinStream (r);
    texture::addRestlessShoal (r);
    texture::addTwinDecks (r);
    texture::addSqueezedCylinder (r);
    texture::addDustyGroove (r);
    texture::addWarpedSide (r);
    texture::addSeasickEcho (r);
    texture::addParlorHorn (r);
    texture::addLittleFourTrack (r);
    texture::addCuriosityCabinet (r);
    texture::addLostProperty (r);
}
} // namespace mr
