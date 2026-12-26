import inet.node.inet.WirelessHost;
import inet.applications.contract.IApp;
import inet.networklayer.configurator.ipv4.Ipv4NetworkConfigurator;
import inet.physicallayer.wireless.ieee802154.packetlevel.Ieee802154NarrowbandScalarRadioMedium;
import inet.environment.common.PhysicalEnvironment;
import inet.visualizer.canvas.integrated.IntegratedCanvasVisualizer;

simple FactoryApp like IApp
{
    parameters:
        int mode;
        string lossMask = default("");
        int maxAge = default(3);
        string outfile;
        @display("i=block/app");
    gates:
        input socketIn;
        output socketOut;
}
network Factory
{
    parameters:
        @display("bgb=900,600");
    submodules:
        configurator: Ipv4NetworkConfigurator { @display("p=40,25"); }
        physicalEnvironment: PhysicalEnvironment { @display("p=130,25"); }
        radioMedium: Ieee802154NarrowbandScalarRadioMedium { @display("p=220,25"); }
        visualizer: IntegratedCanvasVisualizer { @display("p=310,25"); }
        node[30]: WirelessHost;
}
